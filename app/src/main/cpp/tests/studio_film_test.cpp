// O motor da timeline do modo Studio: cortar, aparar, mover e velocidade, à mão e com milhares de gestos ao acaso.
#include <cstdio>
#include <random>
#include <set>
#include "../studio_film.hpp"
using namespace studio;
using namespace studio::film;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { if (fails < 20) std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static constexpr int64_t s = kRate;

static Piece piece(int64_t id, int32_t kind, int64_t start, int64_t length, int64_t total) {
    Piece p;
    p.id = id; p.kind = kind; p.source = 100 + id; p.start = start; p.length = length; p.total = total;
    return p;
}
static Film three() {
    Film f;
    f.lanes.resize(3);
    f.lanes[2].sound = true;
    CHECK(insert(f, 0, piece(1, Animation, 0, 2 * s, 2 * s)) && insert(f, 0, piece(2, Video, 9 * s, 4 * s, 10 * s)) && insert(f, 0, piece(3, Picture, 9 * s, 3 * s, 0)));
    return f;
}
static bool sound(const Film& f) {
    std::set<int64_t> ids;
    for (size_t l = 0; l < f.lanes.size(); ++l) {
        int64_t t = 0;
        for (const Piece& p : f.lanes[l].pieces) {
            if (!ids.insert(p.id).second || !fits(f.lanes[l], p.kind) || p.length < 1 || p.start < t || (l == 0 && p.start != t)) return false;
            if (p.total > 0 && (p.from < 0 || p.from >= p.total || toSource(p.length - 1, p.speed) + p.from > p.total)) return false;
            if (p.fadeIn < 0 || p.fadeOut < 0 || p.fadeIn + p.fadeOut > p.length) return false;
            t = p.end();
        }
    }
    return true;
}

int main() {
    Film f = three();
    const auto main = [&]() -> const std::vector<Piece>& { return f.lanes[0].pieces; };
    CHECK(main().size() == 3 && main()[1].start == 2 * s && main()[2].start == 6 * s && f.length() == 9 * s && sound(f));
    CHECK(!insert(f, 0, piece(9, Sound, 0, s, s)) && !insert(f, 2, piece(9, Video, 0, s, s)));  // o som tem as faixas dele
    // cortar: a mesma imagem no mesmo instante, dos dois lados do corte
    motion::put(f.lanes[0].pieces[1].move, 0, {});
    motion::put(f.lanes[0].pieces[1].move, 240, {100.f, 0.f, 1.f, 0.f, 1.f});
    const Film whole = f;
    CHECK(split(f, 2, 3 * s, 20) && main().size() == 4 && main()[2].id == 20 && main()[2].from == s && f.length() == 9 * s);
    for (int64_t t = 0; t < 9 * s; t += s / 7) {
        const Piece *a = pieceAt(whole.lanes[0], t), *b = pieceAt(f.lanes[0], t);
        CHECK(a && b && a->source == b->source && sourceAt(*a, t) == sourceAt(*b, t) && poseAt(*a, t) == poseAt(*b, t));
    }
    CHECK(!split(f, 20, 3 * s + 10, 21));  // rente à ponta não se corta
    CHECK(pieceAt(f.lanes[0], 9 * s) == nullptr);
    // aparar e voltar a esticar: não se perdeu nada, e não se passa do que existe
    CHECK(trim(f, 20, true, 4 * s) && main()[2].from == 2 * s && main()[2].start == 3 * s && f.length() == 8 * s);
    CHECK(trim(f, 20, true, -90 * s) && main()[2].from == 0 && main()[2].length == 4 * s);
    CHECK(trim(f, 20, false, 900 * s) && main()[2].length == 10 * s);
    CHECK(trim(f, 20, false, 0) && main()[2].length == kLeast);
    CHECK(trim(f, 3, false, 900 * s) && f.length() > 800 * s);  // uma imagem dura o que se quiser
    // apagar: os outros encostam
    f = three();
    CHECK(remove(f, 1) && main()[0].id == 2 && main()[0].start == 0 && !remove(f, 1));
    // mudar a ordem
    f = three();
    CHECK(move(f, 3, 0, 0) && main()[0].id == 3 && main()[1].id == 1 && main()[1].start == 3 * s);
    CHECK(move(f, 3, 0, 100 * s) && main()[2].id == 3);
    CHECK(!move(f, 3, 2, 0) && main().size() == 3);
    // por cima: fica onde se põe, no sítio livre mais perto
    CHECK(move(f, 3, 1, 5 * s) && main().size() == 2 && f.lanes[1].pieces[0].start == 5 * s);
    CHECK(insert(f, 1, piece(5, Text, 4 * s, 2 * s, 0)) && f.lanes[1].pieces[0].id == 5 && f.lanes[1].pieces[0].start == 3 * s);
    CHECK(seenAt(f, 4 * s).size() == 2 && seenAt(f, 4 * s)[1]->id == 5);
    f.lanes[1].hidden = true;
    CHECK(seenAt(f, 4 * s).size() == 1);
    CHECK(trim(f, 5, false, 99 * s) && f.lanes[1].pieces[0].end() == 5 * s);  // encosta ao vizinho
    // velocidade
    f = three();
    CHECK(setSpeed(f, 2, 2000) && main()[1].length == 2 * s && main()[2].start == 4 * s && sourceAt(main()[1], 3 * s) == 2 * s);
    CHECK(setSpeed(f, 2, 500) && main()[1].length == 8 * s && !setSpeed(f, 3, 500));
    CHECK(duplicate(f, 1, 30) && main()[1].id == 30 && main()[1].start == 2 * s && sound(f));
    // a animação cresceu ou encolheu no Desenho
    f = three();
    refit(f, Animation, 101, 5 * s);
    CHECK(main()[0].length == 5 * s && main()[1].start == 5 * s);
    refit(f, Animation, 101, s);
    CHECK(main()[0].length == s && main()[1].start == s && sound(f));
    CHECK(snap(f, s + 100, 500, 3 * s) == s && snap(f, 3 * s - 80, 500, 3 * s) == 3 * s && snap(f, 2 * s, 500, 9 * s) == 2 * s);

    // arrumar o pedaço não mexe nos keyframes, e os dois juntam-se
    Piece q = piece(1, Picture, 0, 4 * s, 0);
    float x, y;
    placeAt(q, s, 640.f, 360.f).apply(10.f, 20.f, &x, &y);
    CHECK(std::fabs(x - 10.f) < 1e-3f && std::fabs(y - 20.f) < 1e-3f);
    motion::put(q.move, 0, {}); motion::put(q.move, 120, {100.f, 0.f, 1.f, 0.f, 1.f});
    const motion::Motion kept = q.move;
    q.base.scale = 2.f; q.base.dy = 30.f; q.flip = true;
    placeAt(q, 2 * s, 640.f, 360.f).apply(640.f, 360.f, &x, &y);
    CHECK(std::fabs(x - 740.f) < 1e-2f && std::fabs(y - 390.f) < 1e-2f && q.move == kept);
    placeAt(q, 0, 640.f, 360.f).apply(650.f, 360.f, &x, &y);
    CHECK(std::fabs(x - 620.f) < 1e-2f);  // ao espelho e ao dobro
    Film g; g.lanes.resize(1); g.lanes[0].pieces.push_back(q);
    Film h;
    CHECK(decode(encode(g), &h) && h.lanes[0].pieces[0].flip && h.lanes[0].pieces[0].base == q.base && h.lanes[0].pieces[0].move == kept);

    // passagens: metade para cada lado do corte, nunca além do meio de um pedaço; cortar não a repete
    {
        Film j = three();
        float u = -1.f;
        CHECK(joinAt(j.lanes[0], 2 * s, &u) < 0 && !moves(j));
        const std::vector<uint8_t> plain = encode(j);
        CHECK(plain[0] == 2);
        Piece& b = j.lanes[0].pieces[1];
        b.joint = Melt; b.blend = s;
        CHECK(halfOf(j.lanes[0], 1) == s / 2 && moves(j));
        CHECK(joinAt(j.lanes[0], 2 * s - s / 2 - 1, &u) < 0 && joinAt(j.lanes[0], 2 * s, &u) == 1 && std::fabs(u - 0.5f) < 1e-4f && joinAt(j.lanes[0], 2 * s + s / 2, &u) < 0);
        b.blend = 3 * s;
        CHECK(halfOf(j.lanes[0], 1) == s);  // o primeiro só tem dois segundos
        CHECK(encode(j)[0] == 3 && decode(encode(j), &h) && h.lanes[0].pieces[1].joint == Melt && h.lanes[0].pieces[1].blend == 3 * s);
        CHECK(split(j, 2, 3 * s, 20) && j.lanes[0].pieces[1].joint == Melt && j.lanes[0].pieces[2].joint == Straight);
        CHECK(move(j, 2, 0, 0) && halfOf(j.lanes[0], 0) == 0);  // o primeiro do filme não tem de onde vir
    }
    // vários de uma vez: um grupo com um pedaço na principal, um em cima e um som
    {
        Film m = three();
        m.lanes.insert(m.lanes.begin() + 1, Lane{});
        for (Lane& l : m.lanes) if (&l != &m.lanes[0]) l.pieces.clear();
        m.lanes.back().sound = true;
        const size_t up = 1, low = m.lanes.size() - 1;
        CHECK(insert(m, up, piece(10, Text, 2 * s + s / 2, s, 0)) && insert(m, low, piece(11, Sound, 3 * s, s, s)));
        m.lanes[0].pieces[1].group = pieceOf(m, 10)->group = pieceOf(m, 11)->group = 77;
        CHECK(together(m, {10}) == (std::set<int64_t>{2, 10, 11}) && together(m, {1}) == std::set<int64_t>{1} && together(m, {999}).empty());
        Film q = m;
        CHECK(moveAll(q, together(q, {2}), 2, 0) && q.lanes[0].pieces[0].id == 2 && sound(q));
        CHECK(pieceOf(q, 10)->start == s / 2 && pieceOf(q, 11)->start == s);  // guardam a distância
        CHECK(moveAll(q, {10}, 10, -5 * s) && pieceOf(q, 10)->start == 0);
        q = m;
        int64_t next = 100;
        std::vector<int64_t> made;
        CHECK(twiceAll(q, together(q, {10}), [&] { return next++; }, &made) && made.size() == 3 && sound(q));
        const Piece *a = pieceOf(q, made[0]), *b = pieceOf(q, made[1]);
        CHECK(a && b && a->group == b->group && a->group != 77 && a->group && b->start - a->start == s / 2 && q.lanes[0].pieces.size() == 4);
        // sem lugar na faixa, muda de faixa em vez de empurrar
        q = m;
        CHECK(insert(q, up, piece(12, Picture, 6 * s, 2 * s, 0)) && moveAll(q, {10}, 10, 6 * s) && pieceOf(q, 10)->start == 6 * s && pieceOf(q, 12)->start == 6 * s && sound(q));
        CHECK(pieceOf(q, 11)->start == 3 * s && q.lanes.back().pieces.size() == 1);
        // o aspeto de um texto grava-se
        pieceOf(m, 10)->name = "Olá"; pieceOf(m, 10)->look = {0xFF8800u, 3, true, true};
        CHECK(decode(encode(m), &h) && pieceOf(h, 10)->look == pieceOf(m, 10)->look && pieceOf(h, 10)->name == "Olá" && pieceOf(h, 10)->group == 77);
    }

    // a câmara e a distância
    {
        const motion::Pose rest, pan{100, 0, 1, 0, 1}, in{0, 0, 2, 0, 1}, both{80, -30, 1.7f, 0.4f, 1};
        const auto where = [&](const motion::Pose& c, int depth, float x) { float u, v; seenFrom(c, 500, 300, depth).apply(x, 300, &u, &v); return u; };
        for (const int d : {-100, -40, 0, 30, 100}) CHECK(seenFrom(rest, 500, 300, d).identity());  // parada, a distância não muda nada
        CHECK(std::fabs(where(pan, 0, 500) - 600) < 0.01f && std::fabs(where(pan, 50, 500) - 550) < 0.01f && std::fabs(where(pan, 100, 500) - 500) < 0.01f && std::fabs(where(pan, -100, 500) - 900) < 0.01f);
        CHECK(std::fabs(seenFrom(in, 500, 300, 0).scale - 2) < 1e-4f && std::fabs(seenFrom(in, 500, 300, 50).scale - 4.f / 3) < 1e-4f && std::fabs(seenFrom(in, 500, 300, 100).scale - 1) < 1e-4f && seenFrom(in, 500, 300, -30).scale > 3);
        float seen = 1;
        seenFrom(in, 500, 300, -100, &seen); CHECK(seen == 0.f);  // já ficou para trás da câmara
        seenFrom(in, 500, 300, 0, &seen); CHECK(seen == 1.f);
        for (int d = -100; d < 100; ++d) CHECK(std::fabs(where(both, d, 620) - where(both, d + 1, 620)) < 40 || d < -15);  // sem saltos de uma distância para a seguinte
        {   // ao pé do plano da câmara é o próprio plano
            const Xform a = motion::xform(both, 500, 300); Xform b = seenFrom(both, 500, 300, 1);
            CHECK(std::fabs(a.scale - b.scale) < 0.03f && std::fabs(a.ox - b.ox) < 15 && std::fabs(a.oy - b.oy) < 15);
        }
        Film m;
        m.lanes.resize(1);
        insert(m, 0, piece(1, Picture, 0, 4 * s, 4 * s));
        stretch(m);
        const std::vector<uint8_t> plain = encode(m);
        CHECK(plain[0] == 1 && !moves(m) && pieceOf(m, kCamera) == &m.camera && m.camera.length == 4 * s);
        Where w; CHECK(!find(m, kCamera, &w) && !split(m, kCamera, s, 9) && !remove(m, kCamera));
        pieceOf(m, 1)->depth = 40; pieceOf(m, 1)->depths[7] = -90;
        CHECK(depthOf(*pieceOf(m, 1), 7) == -50 && depthOf(*pieceOf(m, 1), 8) == 40);
        motion::put(m.camera.move, 0, {}); motion::put(m.camera.move, 120, in);
        CHECK(moves(m) && tickAt(m.camera, 2 * s) == 120 && timeOf(m.camera, 120) == 2 * s);
        Film b;
        CHECK(encode(m)[0] == 4 && decode(encode(m), &b) && encode(b) == encode(m) && b.camera.move == m.camera.move && b.lanes[0].pieces[0].depths == m.lanes[0].pieces[0].depths && b.camera.length == 4 * s);
        CHECK(split(m, 1, s, 2) && pieceOf(m, 2)->depth == 40 && pieceOf(m, 2)->depths == pieceOf(m, 1)->depths);
        std::vector<uint8_t> cut = encode(m); cut.resize(cut.size() - 5); CHECK(!decode(cut, &b));
    }

    // gestos ao acaso: as regras valem sempre, e o que se grava lê-se igual
    std::mt19937 rng(7);
    const auto any = [&](int64_t lo, int64_t hi) { return std::uniform_int_distribution<int64_t>(lo, hi)(rng); };
    {   // um cenário 3D: fica por trás dos desenhos, que mudam de faixa sem mudar de instante; e guarda-se de que lado se vê
        Film r;
        r.lanes.resize(1);
        insert(r, 0, piece(1, Animation, 0, 2 * s, 2 * s)); insert(r, 0, piece(2, Animation, 2 * s, 3 * s, 3 * s));
        const std::vector<uint8_t> was = encode(r);
        Piece w = piece(9, World, s, 3 * s, 0);
        w.turn = 0.7f; w.tilt = -0.2f;
        CHECK(behind(r, w) && r.lanes[0].pieces.size() == 1 && r.lanes[0].pieces[0].kind == World && r.lanes[0].pieces[0].start == 0 && r.lanes[0].pieces[0].length == 5 * s);
        CHECK(r.lanes[1].pieces.size() == 2 && r.lanes[1].pieces[1].start == 2 * s);
        Film b;
        CHECK(decode(encode(r), &b) && encode(b) == encode(r) && pieceOf(b, 9)->turn == 0.7f && pieceOf(b, 9)->tilt == -0.2f);
        {   // o andar à volta também se guarda, keyframe a keyframe, e só então muda a versão
            Film m = r;
            motion::Pose q; q.turn = 1.5f; q.tilt = 0.25f;
            motion::put(pieceOf(m, 9)->move, 0, {}); motion::put(pieceOf(m, 9)->move, 1000, q);
            CHECK(encode(r)[0] == 5 && encode(m)[0] == 6 && decode(encode(m), &b) && encode(b) == encode(m));
            CHECK(pieceOf(b, 9)->move == pieceOf(m, 9)->move && std::fabs(motion::at(pieceOf(b, 9)->move, 500).turn - 0.75f) < 1e-4f);
        }
        CHECK(behind(r, piece(10, World, 0, s, 0)) && r.lanes[0].pieces.size() == 2);  // o segundo cenário fica na mesma faixa
        remove(r, 9); remove(r, 10);
        CHECK(was[0] == encode(r)[0]);  // sem cenários o filme grava-se como dantes
    }
    for (int round = 0; round < 60; ++round) {
        Film r;
        r.lanes.resize(4);
        r.lanes[3].sound = true;
        int64_t next = 1;
        for (int step = 0; step < 300; ++step) {
            const int64_t id = any(1, next), at = any(-s, 40 * s);
            if (any(0, 5) == 0) if (Piece* p = pieceOf(r, id)) { p->depth = static_cast<int32_t>(any(-100, 100)); if (any(0, 1)) p->depths[any(1, 5)] = static_cast<int32_t>(any(1, 90)); p->group = any(0, 4); p->joint = static_cast<int32_t>(any(0, kJoints - 1)); p->blend = p->joint ? any(kShortJoint, kLongJoint) : 0; }
            if (any(0, 9) == 0) { std::vector<int64_t> made; const std::set<int64_t> ids = together(r, {id, any(1, next)}); if (any(0, 1)) moveAll(r, ids, id, at); else if (ids.size() < 6) twiceAll(r, ids, [&] { return next++; }, &made); CHECK(sound(r)); }
            switch (any(0, 7)) {
                case 0: case 1: { const int32_t kind = static_cast<int32_t>(any(0, kKinds - 1)); const int64_t total = kind == Picture || kind == Text || kind == World ? 0 : any(1, 12 * s);
                                  Piece p = piece(next++, kind, at, total ? total : any(1, 5 * s), total); p.fadeIn = p.length / 3; p.fadeOut = p.length / 2; if (kind == World) p.turn = static_cast<float>(any(-3, 3)) * 0.5f; insert(r, static_cast<size_t>(any(0, 3)), p); break; }
                case 2: move(r, id, static_cast<size_t>(any(0, 3)), at); break;
                case 3: trim(r, id, true, at); break;
                case 4: trim(r, id, false, at); break;
                case 5: if (split(r, id, at, next)) ++next; break;
                case 6: setSpeed(r, id, static_cast<int32_t>(any(50, 12000))); break;
                default: if (any(0, 2)) { if (duplicate(r, id, next)) ++next; } else remove(r, id);
            }
            CHECK(sound(r));
        }
        Film back;
        const std::vector<uint8_t> bytes = encode(r);
        CHECK(decode(bytes, &back) && encode(back) == bytes);
        std::vector<uint8_t> cut(bytes.begin(), bytes.end() - 3);
        CHECK(!decode(cut, &back));
        for (int k = 0; k < 40; ++k) {  // um ficheiro estragado não rebenta com nada
            std::vector<uint8_t> bad = bytes;
            for (int j = 0; j < 4; ++j) bad[static_cast<size_t>(any(4, static_cast<int64_t>(bad.size()) - 1))] = static_cast<uint8_t>(any(0, 255));
            Film x;
            if (decode(bad, &x)) for (const Lane& l : x.lanes) { int64_t t = 0; for (const Piece& p : l.pieces) { CHECK(p.start >= t && p.length >= 1); t = p.end(); } }
        }
    }
    // a curva de velocidade: por dentro muda, por fora dura e mostra o mesmo; cortada em qualquer sítio não salta
    for (int kind = 1; kind <= kRampCount; ++kind) {
        Film f;
        f.lanes.resize(1);
        Piece p;
        p.id = 1; p.kind = Video; p.source = 1; p.total = 20 * s; p.from = s; p.speed = 1500; p.length = 6 * s; p.ramp.kind = kind;
        f.lanes[0].pieces.push_back(p);
        if (kind == kRampCount) { f.lanes[0].pieces[0].ramp.kind = 99; tidy(f); CHECK(!f.lanes[0].pieces[0].ramp.kind); break; }  // o que não existe não entra
        CHECK(passed(p, 0) == 0 && passed(p, p.length) == toSource(p.length, p.speed) && reached(p, toSource(p.length, p.speed)) == p.length);
        int64_t last = -1;
        for (int64_t t = 0; t <= p.length; t += s / 50) { const int64_t v = passed(p, t); CHECK(v >= last); last = v; if (t > 0 && t < p.length) CHECK(std::llabs(reached(p, v) - t) < 12); }
        const auto fast = [&](double u) { const int64_t at = static_cast<int64_t>(u * static_cast<double>(p.length)); return static_cast<double>(passed(p, at + s / 20) - passed(p, at)) / (s / 20); };
        if (kind == 1) CHECK(fast(0.48) < 0.6 && fast(0.02) > 2.);
        Film g;
        CHECK(decode(encode(f), &g) && g.lanes[0].pieces[0].ramp == p.ramp && encode(g) == encode(f));
        for (const double u : {0.13, 0.5, 0.71}) {
            Film h = f;
            const int64_t at = static_cast<int64_t>(u * static_cast<double>(p.length));
            CHECK(split(h, 1, at, 2) && h.lanes[0].pieces.size() == 2);
            for (int64_t t = 0; t < p.length; t += s / 40) { const Piece& q = h.lanes[0].pieces[t < at ? 0 : 1]; CHECK(std::llabs(sourceAt(q, t) - sourceAt(p, t)) < s / 100); }
        }
    }
    if (!fails) std::printf("studio_film_test OK\n");
    return fails ? 1 : 0;
}
