// Desenhos plantados num cenário 3D: a folha fica lá dentro como um cartão em pé, de frente para a vista em que lá foi posta. O que está à
// frente tapa-a, a câmara anda à volta dela como do resto, e faz sombra. Aqui só contas: onde ela fica e como se vê, para a GPU e para a CPU.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "studio_scene.hpp"
#include "studio_scenery.hpp"
#include "studio_xform.hpp"

namespace studio::seat {

using world::Mat;
using world::Vec;

/** Um cenário 3D do filme, visto numa imagem. */
inline scenery::Shot sightOf(const film::Part& p, float w, float h) {
    scenery::Shot s;
    s.time = static_cast<float>(static_cast<double>(p.us) * 1e-6);
    s.turn = p.turn; s.tilt = p.tilt; s.walk = p.walk; s.place = p.place; s.frame = p.frame; s.fw = w; s.fh = h;
    return s;
}

/** Uma folha dentro do cenário: o ponto (x, y) do filme está em [o] + x [u] + y [v]. */
struct Plane {
    Vec o, u, v;
    Bend seen;         // e daí para a imagem
    float deep = 1.f;  // a que distância se vê o meio dela, em partes da distância do plano da câmara (menos de 0: ficou para trás)
    Vec at(float x, float y) const { return o + u * x + v * y; }
};
inline Plane planeOf(const scenery::Ready& r, const film::Seat& s, int32_t depth, const scenery::Shot& now) {
    scenery::Shot then = now;
    then.time = static_cast<float>(static_cast<double>(s.us) * 1e-6);
    then.turn = s.turn; then.tilt = s.tilt; then.walk = s.walk; then.place = s.at; then.frame = {};
    const scenery::View was = scenery::view(r, then), is = scenery::view(r, now);
    // de uma ponta à outra do cenário, com o meio dele no meio
    const float d = std::max(-1.f, std::min(1.f, static_cast<float>(depth) / 100.f)), room = d < 0.f ? std::min(r.reach, was.plane * 0.9f) : r.reach, far = was.plane + room * d;
    const float k = now.fh * 0.5f / std::tan(was.yfov * 0.5f), step = far / k, cx = now.fw * 0.5f, cy = now.fh * 0.5f;
    const Mat out = world::inverse(was.back);
    Plane p;
    p.o = out.point({-cx * step, cy * step, -far});
    p.u = out.point({(1.f - cx) * step, cy * step, -far}) - p.o;
    p.v = out.point({-cx * step, (cy - 1.f) * step, -far}) - p.o;
    const Vec o = is.back.point(p.o), u = is.back.point(p.o + p.u) - o, v = is.back.point(p.o + p.v) - o;
    const float e = now.fh * 0.5f / std::tan(is.yfov * 0.5f), n = 1.f / std::max(1e-9f, far);
    Bend b;
    const Vec all[3] = {u, v, o};
    for (int i = 0; i < 3; ++i) {
        const Vec q = all[i] * n;
        b.m[i] = -cx * q.z + e * q.x; b.m[3 + i] = -cy * q.z - e * q.y; b.m[6 + i] = -q.z;
    }
    p.seen = now.frame.plain().after(b);
    p.deep = -(o + u * cx + v * cy).z / std::max(1e-9f, was.plane);
    return p;
}

/**
 * A que [depth] há de ficar uma folha posta agora em [s], para o ponto (x, y) do filme pousar no que lá se vê do cenário: com os pés no chão,
 * ou encostada ao que estiver por trás. Falso se por trás só há céu.
 */
inline bool standing(const scenery::Ready& r, const film::Seat& s, float x, float y, float w, float h, int32_t* depth) {
    scenery::Shot then;
    then.time = static_cast<float>(static_cast<double>(s.us) * 1e-6);
    then.turn = s.turn; then.tilt = s.tilt; then.walk = s.walk; then.place = s.at; then.fw = w; then.fh = h;
    const scenery::View v = scenery::view(r, then);
    const float k = h * 0.5f / std::tan(v.yfov * 0.5f);
    const Mat out = world::inverse(v.back);
    const Vec eye = out.point({0, 0, 0}), way = out.point({(x - w * 0.5f) / k, (h * 0.5f - y) / k, -1.f}) - eye;
    float best = 1e30f;
    for (const world::Node& o : r.world.nodes) if (o.mesh >= 0) for (const world::Part& p : r.world.meshes[static_cast<size_t>(o.mesh)]->parts) {
        const std::vector<Vec> at = r.world.points(o, p, v.pose);
        for (size_t i = 0; i + 2 < p.index.size(); i += 3) {
            const Vec a = at[p.index[i]], e = at[p.index[i + 1]] - a, f = at[p.index[i + 2]] - a, n = cross(way, f), q = eye - a, m = cross(q, e);
            const float det = dot(e, n);
            if (std::fabs(det) < 1e-12f) continue;
            const float b = dot(q, n) / det, c = dot(way, m) / det, t = dot(f, m) / det;
            if (b >= 0.f && c >= 0.f && b + c <= 1.f && t > v.plane * 0.02f && t < best) best = t;
        }
    }
    if (best > 1e29f) return false;
    const float room = best < v.plane ? std::min(r.reach, v.plane * 0.9f) : r.reach;
    *depth = static_cast<int32_t>(std::max(-100.f, std::min(100.f, std::floor((best - v.plane) / std::max(1e-9f, room) * 100.f))));  // para o lado de cá: os pés não se enterram
    return true;
}

/** Como o pedaço [p] do filme, plantado, se vê em [t]: do filme (sem câmara nenhuma) para o filme como ele se mostra. Falso se não está em cenário nenhum. */
inline bool seenAt(const film::Film& f, const film::Piece& p, int64_t t, float w, float h, Bend* out) {
    if (!p.seat.on) return false;
    static const pdoc::Doc none;
    field::Field size;
    size.fw = static_cast<int>(w); size.fh = static_cast<int>(h);
    film::Film below;  // só os cenários que estão por baixo dele
    below.camera = f.camera;
    for (const film::Lane& l : f.lanes) {
        if (std::any_of(l.pieces.begin(), l.pieces.end(), [&](const film::Piece& q) { return q.id == p.id; })) break;
        if (std::any_of(l.pieces.begin(), l.pieces.end(), [](const film::Piece& q) { return q.kind == film::World; })) below.lanes.push_back(l);
    }
    const film::Scene s = film::sceneAt(below, none, size, 24, t, {});
    const int host = film::hostOf(s.parts, below, p.seat);
    if (host < 0) return false;
    const film::Part& at = s.parts[static_cast<size_t>(host)];
    const auto ready = scenery::cabinet().look(at.world, nullptr);
    if (!ready) return false;
    *out = planeOf(*ready, p.seat, p.depth, sightOf(at, w, h)).seen;
    return true;
}
/** [b] ao pé de ([x], [y]), como lugar sem perspetiva: é com ele que os dedos mexem na folha. */
inline Xform nearby(const Bend& b, float x, float y) {
    float a[2], u[2], v[2];
    b.apply(x, y, &a[0], &a[1]); b.apply(x + 1.f, y, &u[0], &u[1]); b.apply(x, y + 1.f, &v[0], &v[1]);
    for (int i = 0; i < 2; ++i) { u[i] -= a[i]; v[i] -= a[i]; }
    Xform o;
    o.scale = std::max(1e-3f, std::sqrt(std::fabs(u[0] * v[1] - u[1] * v[0])));
    o.angle = std::atan2(u[1] - v[0], u[0] + v[1]);
    float px, py;
    o.apply(x, y, &px, &py);
    o.ox = a[0] - px; o.oy = a[1] - py;
    return o;
}

/**
 * Prepara os pedaços plantados de [s]: cada um pinta-se à parte, já do tamanho com que se vai ver, e o cenário dele põe-no no sítio.
 * [ready](i) dá o cenário do pedaço i. Um pedaço cujo cenário ainda não está pronto vê-se como os outros.
 */
template <class F> std::vector<scenery::Pin> settle(film::Scene& s, F&& ready, int w, int h) {
    std::vector<scenery::Pin> pins;
    const float W = static_cast<float>(w), H = static_cast<float>(h);
    for (size_t i = 0; i < s.parts.size(); ++i) {
        film::Part& p = s.parts[i];
        if (p.host < 0) continue;
        const film::Part& at = s.parts[static_cast<size_t>(p.host)];
        const std::shared_ptr<const scenery::Ready> r = ready(static_cast<size_t>(p.host));
        if (!r) continue;
        const Plane plane = planeOf(*r, p.seat, p.depth, sightOf(at, s.w, s.h));
        scenery::Pin pin;
        pin.part = i; pin.host = static_cast<size_t>(p.host); pin.deep = plane.deep;
        pin.opacity = std::max(0.f, std::min(1.f, (plane.deep - 0.02f) / 0.06f));  // a câmara passou por ela
        const Bend flat = p.place.plain(), way = plane.seen.after(flat.inverse()), back = plane.seen.inverse();  // [way]: da imagem sem 3D para a verdadeira
        // o que se vê da folha, e a que tamanho
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, most = 0.f;
        constexpr int kGrid = 6;
        for (int j = 0; j <= kGrid && pin.opacity > 0.f; ++j) for (int k = 0; k <= kGrid; ++k) {
            const float X = W * static_cast<float>(k) / kGrid, Y = H * static_cast<float>(j) / kGrid;
            const float* m = back.m;
            const float z = m[6] * X + m[7] * Y + m[8];
            if (std::fabs(z) < 1e-9f) continue;
            float x = (m[0] * X + m[1] * Y + m[2]) / z, y = (m[3] * X + m[4] * Y + m[5]) / z;
            if (plane.seen.m[6] * x + plane.seen.m[7] * y + plane.seen.m[8] <= 1e-4f) continue;
            x = std::max(-0.5f * s.w, std::min(1.5f * s.w, x)); y = std::max(-0.5f * s.h, std::min(1.5f * s.h, y));
            float fx, fy, a[2], b[2], c[2];
            flat.apply(x, y, &fx, &fy);
            way.apply(fx, fy, &a[0], &a[1]); way.apply(fx + 1.f, fy, &b[0], &b[1]); way.apply(fx, fy + 1.f, &c[0], &c[1]);
            most = std::max(most, std::sqrt(std::fabs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]))));
            x0 = std::min(x0, fx); x1 = std::max(x1, fx); y0 = std::min(y0, fy); y1 = std::max(y1, fy);
        }
        Xform lead;
        if (!(x1 - x0 > 1e-3f && y1 - y0 > 1e-3f && most > 1e-4f)) pin.opacity = 0.f;
        else {
            float off = 0.f;
            for (const float X : {0.f, W}) for (const float Y : {0.f, H}) { float a, b; way.apply(X, Y, &a, &b); off = std::max(off, std::max(std::fabs(a - X), std::fabs(b - Y))); }
            if (off > 0.05f) {
                const float mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f, fit = std::min(W / (x1 - x0), H / (y1 - y0));
                lead.scale = std::min(8.f, std::min(most, std::max(fit, 1e-3f)));
                float tx, ty;
                way.apply(mx, my, &tx, &ty);
                const float rx = (x1 - x0) * 0.5f * lead.scale, ry = (y1 - y0) * 0.5f * lead.scale;
                if (tx - rx < -2.f || tx + rx > W + 2.f) tx = W * 0.5f;
                if (ty - ry < -2.f || ty + ry > H + 2.f) ty = H * 0.5f;
                lead.ox = tx - mx * lead.scale; lead.oy = ty - my * lead.scale;
            }
        }
        if (pin.opacity > 0.f) {
            const Bend home = lead.plain().after(flat).inverse();
            for (int k = 0; k < 4; ++k) {
                float x, y;
                home.apply(k & 1 ? W : 0.f, k & 2 ? H : 0.f, &x, &y);
                pin.at[k] = plane.at(x, y);
            }
            if (!lead.identity()) {
                for (film::Sheet& q : p.sheets) { q.view = lead.after(q.view); q.base = lead.after(q.base); }
                if (!p.loose) { p.frame = lead.after(p.frame); p.whole = false; }
            }
        }
        pins.push_back(pin);
    }
    return pins;
}

}  // namespace studio::seat
