// A capa de um projeto: o frame onde se ficou, em pequeno, para a lista de projetos. Lê-se o documento no fio principal e pinta-se
// num fio à parte; até estar pronta fica a capa anterior.
// Ficheiro: "ANCV", largura u16, altura u16, e depois os píxeis RGB.
#pragma once
#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "studio_app.hpp"
#include "studio_clip.hpp"
#include "studio_dpaint.hpp"
#include "studio_pool.hpp"
#include "studio_scene.hpp"
#include "studio_scenery.hpp"
#include "studio_seat.hpp"

namespace studio::cover {

constexpr int kSide = 480;  // o lado maior

struct Picture {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;  // opaca
};

inline bool save(const std::string& path, const Picture& p) {
    if (p.w < 1 || p.h < 1 || p.w > 0xFFFF || p.h > 0xFFFF) return false;
    std::vector<uint8_t> b(8 + static_cast<size_t>(p.w) * p.h * 3);
    std::memcpy(b.data(), "ANCV", 4);
    b[4] = static_cast<uint8_t>(p.w); b[5] = static_cast<uint8_t>(p.w >> 8);
    b[6] = static_cast<uint8_t>(p.h); b[7] = static_cast<uint8_t>(p.h >> 8);
    for (size_t i = 0; i < static_cast<size_t>(p.w) * p.h; ++i) std::memcpy(&b[8 + 3 * i], &p.rgba[4 * i], 3);
    const std::string tmp = path + ".tmp";
    std::FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const bool wrote = std::fwrite(b.data(), 1, b.size(), f) == b.size();
    if (std::fclose(f) == 0 && wrote && std::rename(tmp.c_str(), path.c_str()) == 0) return true;
    std::remove(tmp.c_str());
    return false;
}

inline bool load(const std::string& path, Picture* p) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t h[8];
    bool ok = std::fread(h, 1, 8, f) == 8 && std::memcmp(h, "ANCV", 4) == 0;
    if (ok) {
        p->w = h[4] | h[5] << 8;
        p->h = h[6] | h[7] << 8;
        ok = p->w > 0 && p->h > 0 && p->w <= 2048 && p->h <= 2048;
    }
    if (ok) {
        const size_t n = static_cast<size_t>(p->w) * p->h;
        std::vector<uint8_t> rgb(n * 3);
        ok = std::fread(rgb.data(), 1, rgb.size(), f) == rgb.size();
        p->rgba.assign(n * 4, 255);
        if (ok) for (size_t i = 0; i < n; ++i) std::memcpy(&p->rgba[4 * i], &rgb[3 * i], 3);
    }
    std::fclose(f);
    return ok;
}

/** O que é preciso para a pintar, já sem depender do projeto. */
struct Scene {
    int w = 0, h = 0;
    Xform view;
    struct Sheet { std::vector<dpaint::Item> items; int opacity = 100; Xform view; style::Style style; bool clip = false; bones::Ref skin; };
    std::vector<Sheet> sheets;  // de baixo para cima
};

/** O desenho da camada que se vê nesse frame; -1 = nenhum. */
inline int64_t shownAt(const pdoc::Doc& doc, int64_t frame, const pdoc::Layer& l) {
    const int64_t id = pdoc::Doc::opacityAt(l, frame) > 0 ? doc.drawingAt(l, frame) : -1;
    const auto d = doc.drawings.find(id);
    return id >= 0 && d != doc.drawings.end() && !d->second.strokes.empty() ? id : -1;
}
/** O frame [frame], visto por [view], numa imagem de [w] x [h]. */
inline Scene sceneAt(app::Session& S, int64_t frame, const Xform& view, int w, int h) {
    Scene c;
    c.w = w; c.h = h;
    c.view = view;
    const pdoc::Doc& doc = S.project()->doc;
    style::visible(doc.layers, [&](const pdoc::Layer& l) { return shownAt(doc, frame, l) >= 0; }, [&](const pdoc::Layer& l, bool clip) {
        Scene::Sheet s;
        s.style = l.style; s.clip = clip;
        s.opacity = pdoc::Doc::opacityAt(l, frame);
        s.view = view.after(motion::xformAt(l.move, frame));
        s.skin = S.skinOf(l, frame);
        dpaint::loadDrawing(*S.project(), shownAt(doc, frame, l), &s.items);
        c.sheets.push_back(std::move(s));
    });
    return c;
}
/** O frame atual ou, se estiver em branco, o primeiro que não esteja. */
inline Scene sceneOf(app::Session& S) {
    if (!S.isOpen()) return {};
    const pdoc::Doc& doc = S.project()->doc;
    auto drawn = [&](int64_t frame) { return std::any_of(doc.layers.begin(), doc.layers.end(), [&](const pdoc::Layer& l) { return l.kind == 0 && shownAt(doc, frame, l) >= 0; }); };
    int64_t frame = S.frame();
    if (!drawn(frame)) for (int64_t f = 0; f < doc.length(); ++f) if (drawn(f)) { frame = f; break; }
    Xform view;
    view.scale = static_cast<float>(kSide) / static_cast<float>(std::max(S.field().fw, S.field().fh));
    return sceneAt(S, frame, S.through(field::onFrame(view, S.field()), frame), std::max(1, static_cast<int>(std::lround(S.field().fw * view.scale))), std::max(1, static_cast<int>(std::lround(S.field().fh * view.scale))));
}

/** Uma camada pintada na CPU, com o aspeto dela: ver studio_style.hpp. [base]: a folha, sem o movimento da camada. */
inline style::Leaf leafOf(const std::vector<dpaint::Item>& items, const Xform& view, const Xform& base, const style::Style& style, bool clip, int opacity, int w, int h, const bones::Ref& skin = nullptr) {
    const auto painted = [&](const Xform& X, int pw, int ph) {
        canvas::Layer L(pw, ph);
        dpaint::paintPosed(L, items, &X, skin);
        style::Plane p(pw, ph);
        for (int y = 0; y < ph; ++y) for (int x = 0; x < pw; ++x)
            if (const canvas::Tile* t = L.tile(x / canvas::kTile, y / canvas::kTile))
                for (int k = 0; k < 4; ++k) p.at(x, y)[k] = static_cast<float>((*t)[static_cast<size_t>(((y % canvas::kTile) * canvas::kTile + x % canvas::kTile) * 4 + k)]) / 255.f;
        return p;
    };
    const style::Cells c = style::cellsOf(style, base, w, h);
    if (!c.on) return {painted(view, w, h), static_cast<float>(opacity) / 100.f, style, clip, base.scale};
    const style::Plane small = painted(c.paint.after(base.inverse().after(view)), c.w, c.h);
    style::Plane out(w, h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float u, v;
        c.show.invert(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, &u, &v);
        style::cellAt(small, u, v, c.show.scale, out.at(x, y));
    }
    return {std::move(out), static_cast<float>(opacity) / 100.f, style, clip, base.scale};
}

/** Pinta-o sobre o papel ou, com [clear], sem ele (cores multiplicadas pela transparência). */
inline Picture paint(const Scene& c, bool clear = false) {
    Picture p;
    p.w = c.w; p.h = c.h;
    p.rgba.assign(static_cast<size_t>(c.w) * c.h * 4, clear ? 0 : 255);
    if (std::any_of(c.sheets.begin(), c.sheets.end(), [](const Scene::Sheet& s) { return !s.style.plain(); })) {
        std::vector<style::Leaf> list;
        for (const Scene::Sheet& s : c.sheets) list.push_back(leafOf(s.items, s.view, c.view, s.style, s.clip, s.opacity, c.w, c.h, s.skin));
        style::Plane all(c.w, c.h);
        std::fill(all.px.begin(), all.px.end(), clear ? 0.f : 1.f);
        style::stack(list, all, [](int, int) { return true; });
        for (size_t i = 0; i < p.rgba.size(); ++i) p.rgba[i] = static_cast<uint8_t>(std::max(0.f, std::min(255.f, all.px[i] * 255.f + 0.5f)));
        return p;
    }
    for (const Scene::Sheet& s : c.sheets) {
        canvas::Layer L(c.w, c.h);
        dpaint::paintPosed(L, s.items, &s.view, s.skin);
        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x) {
                const canvas::Tile* t = L.tile(x / canvas::kTile, y / canvas::kTile);
                if (!t) continue;
                const uint8_t* q = t->data() + ((y % canvas::kTile) * canvas::kTile + x % canvas::kTile) * 4;
                if (!q[3]) continue;
                uint8_t* d = &p.rgba[(static_cast<size_t>(y) * c.w + x) * 4];
                const int a = q[3] * s.opacity / 100;
                for (int k = 0; k < 4; ++k) d[k] = static_cast<uint8_t>(std::min(255, q[k] * s.opacity / 100 + (d[k] * (255 - a) + 127) / 255));
            }
    }
    return p;
}

/** O filme num instante, com os desenhos já lidos: pinta-se em qualquer fio. */
struct Shot { film::Scene scene; std::map<int64_t, std::vector<dpaint::Item>> items; std::vector<std::shared_ptr<const clip::Shot>> videos; std::vector<std::shared_ptr<const scenery::Ready>> worlds; bool free = false; };  // [free]: pinta também fora do quadro do filme
using seat::sightOf;
/** Onde fica a cor de um pedaço: a do vídeo segue a imagem dele, a do resto o quadro do filme. */
inline grade::Where whereOf(const film::Part& p, const film::Scene& c) {
    grade::Where at;
    at.film = c.view; at.piece = p.frame;
    at.w = c.w; at.h = c.h; at.iw = c.w; at.ih = c.h;
    if (p.file >= 0) { const clip::Spot b = clip::spotIn(p.w, p.h, c.w, c.h); at.x = b.x; at.y = b.y; at.iw = b.w; at.ih = b.h; }
    at.seed = p.seed;
    return at;
}
inline fx::Where fxOf(const film::Part& p, const film::Scene& c) { return {whereOf(p, c), (p.file >= 0 || p.world >= 0) && !p.cut, p.coat ? 1.f : p.opacity}; }
/** De onde se leem os cenários: do projeto aberto. */
inline void shelve(app::Session& S) {
    scenery::cabinet().project = S.projectSerial();
    scenery::cabinet().read = [&S](int64_t file, std::vector<uint8_t>* out) { return S.isOpen() && S.project()->openFile(file, out); };
}
/** [exact]: para exportar, com a imagem certa de cada vídeo; se não, a que houver. */
inline Shot shotOf(app::Session& S, film::Scene c, bool exact = false) {
    Shot s;
    clip::Booth& videos = clip::booth(exact);
    videos.turn();
    bool late = false;
    for (const film::Part& p : c.parts) s.videos.push_back(p.file < 0 ? nullptr : exact ? videos.exact(p.piece, p.file, p.us) : videos.look(p.piece, p.file, p.us, &late));
    for (const film::Part& p : c.parts) s.worlds.push_back(p.world < 0 ? nullptr : exact ? scenery::cabinet().exact(p.world) : scenery::cabinet().look(p.world, &late));
    for (const film::Part& p : c.parts) for (const film::Sheet& d : p.sheets) if (!s.items.count(d.drawing)) dpaint::loadDrawing(*S.project(), d.drawing, &s.items[d.drawing]);
    if (!exact && S.live.image) for (auto& [id, items] : s.items) for (dpaint::Item& it : items) if (it.isImage && it.blob == S.live.blob) {  // a fotografia que se está a retocar
        dpaint::resizeImage(&it, S.live.image->w, S.live.image->h);
        it.img.rgba = S.live.image->rgba;
    }
    s.scene = std::move(c);
    return s;
}
/** Pinta-o na CPU, por cima de [out] ([w] x [h]: opaco, ou todo transparente para o ter sem papel): só mexe no que está dentro do quadro dele. */
inline void paintFilm(const Shot& given, uint8_t* out, int stride, int w, int h) {
    // os que estão dentro de um cenário 3D pintam-se à parte, e é ele que os põe no sítio
    Shot moved;
    std::vector<scenery::Pin> pins;
    std::vector<std::vector<uint8_t>> cards;
    if (std::any_of(given.scene.parts.begin(), given.scene.parts.end(), [](const film::Part& p) { return p.host >= 0; })) {
        moved = given;
        pins = seat::settle(moved.scene, [&](size_t i) { return i < given.worlds.size() ? given.worlds[i] : nullptr; }, w, h);
        for (scenery::Pin& q : pins) {
            Shot one;
            one.items = moved.items;
            one.scene.w = moved.scene.w; one.scene.h = moved.scene.h; one.scene.view = moved.scene.view;
            one.scene.parts = {moved.scene.parts[q.part]};
            one.scene.parts[0].host = -1; one.scene.parts[0].mixed = false;
            if (q.part < moved.videos.size()) one.videos = {moved.videos[q.part]};
            one.free = true;
            cards.emplace_back(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, uint8_t{0});
            if (q.opacity > 0.f) paintFilm(one, cards.back().data(), w * 4, w, h);
            q.w = w; q.h = h;
        }
        for (size_t i = 0; i < pins.size(); ++i) pins[i].px = cards[i].data();
    }
    const Shot& shot = pins.empty() ? given : moved;
    const film::Scene& c = shot.scene;
    const auto inside = [&](const Xform& X, float x, float y) {
        float u, v;
        X.invert(x, y, &u, &v);
        const auto in = [](float d) { return std::max(0.f, std::min(1.f, d + 0.5f)); };
        return in(std::min(u, c.w - u) * X.scale) * in(std::min(v, c.h - v) * X.scale);
    };
    float ax, ay, bx, by;
    const film::Scene::Window seen = c.window();
    ax = ay = 1e9f; bx = by = -1e9f;
    for (const float u : {0.f, seen.w}) for (const float v : {0.f, seen.h}) { float x, y; seen.view.apply(u, v, &x, &y); ax = std::min(ax, x); ay = std::min(ay, y); bx = std::max(bx, x); by = std::max(by, y); }
    if (shot.free) { ax = ay = 0.f; bx = static_cast<float>(w); by = static_cast<float>(h); }
    const int x0 = std::max(0, static_cast<int>(ax)), y0 = std::max(0, static_cast<int>(ay)), x1 = std::min(w, static_cast<int>(bx) + 1), y1 = std::min(h, static_cast<int>(by) + 1);
    if (x1 <= x0 || y1 <= y0) return;
    const size_t n = static_cast<size_t>(x1 - x0) * static_cast<size_t>(y1 - y0);
    std::vector<float> sum(n * 4, w > 0 && out[3] ? 255.f : 0.f);
    std::vector<float> page;  // o que está por baixo de dois pedaços que se dissolvem um no outro
    for (size_t at = 0; at < c.parts.size(); ++at) {
        const film::Part& p = c.parts[at];
        const bool pinned = std::any_of(pins.begin(), pins.end(), [&](const scenery::Pin& q) { return q.part == at; });
        if (p.plain) {
            const float rgb[4] = {static_cast<float>(p.rgb >> 16 & 255), static_cast<float>(p.rgb >> 8 & 255), static_cast<float>(p.rgb & 255), 255.f};
            for (size_t i = 0; i < sum.size(); ++i) sum[i] = rgb[i & 3] * p.opacity + sum[i] * (1.f - p.opacity);
            continue;
        }
        if (p.coat) {  // o que já lá está, com a cor e os efeitos dela por cima
            const std::vector<float> was = sum;
            grade::apply(p.grade, whereOf(p, c), sum, x0, y0, x1 - x0, y1 - y0, 255.f);
            fx::apply(p.effects, fxOf(p, c), sum, x0, y0, x1 - x0, y1 - y0, 255.f);
            for (size_t i = 0; i < sum.size(); i += 4) { const float a = std::min(1.f, sum[i + 3] / 255.f) * p.opacity; for (size_t k = 0; k < 4; ++k) sum[i + k] = sum[i + k] * p.opacity + was[i + k] * (1.f - a); }
            continue;
        }
        const bool pair = at + 1 < c.parts.size() && c.parts[at + 1].mixed;
        const auto join = [](float* over, const float* under, int mode) {  // [over] fica com o que dá pô-lo por cima de [under]
            float d[4], s[4];
            for (int k = 0; k < 4; ++k) { d[k] = under[k] / 255.f; s[k] = std::min(1.f, over[k] / 255.f); }
            style::over(d, s, mode, false);
            for (int k = 0; k < 4; ++k) over[k] = d[k] * 255.f;
        };
        const int alone = pair || p.mixed ? 0 : p.mode;
        if (pair) { page.swap(sum); sum.assign(n * 4, 0.f); }
        const float keep = p.mixed ? 0.f : 1.f;  // a dissolver, somam-se
        struct Join {  // no fim do par, junta-se ao que lá estava
            std::vector<float>&sum, &page; const bool last; const int mode; const decltype(join)& join_;
            ~Join() { if (last && mode) { for (size_t i = 0; i < sum.size(); i += 4) join_(&sum[i], &page[i], mode); return; } if (last) for (size_t i = 0; i < sum.size(); i += 4) { const float a = std::min(1.f, sum[i + 3] / 255.f); for (size_t k = 0; k < 4; ++k) sum[i + k] += page[i + k] * (1.f - a); } }
        } joined{sum, page, p.mixed, p.mode, join};
        if (pinned) continue;
        struct Dye {  // um pedaço com cor pinta-se sozinho, e só depois se junta
            std::vector<float>&sum, under; const film::Part& p; const film::Scene& c; const float keep; const int x, y, w, h, mode; const decltype(join)& join_;
            Dye(std::vector<float>& s, const film::Part& part, const film::Scene& scene, float k, int x0, int y0, int x1, int y1, int m, const decltype(join)& j) : sum(s), p(part), c(scene), keep(k), x(x0), y(y0), w(x1 - x0), h(y1 - y0), mode(m), join_(j) { if (p.dyed() || mode) { under.assign(sum.size(), 0.f); under.swap(sum); } }
            ~Dye() {
                if (under.empty()) return;
                grade::apply(p.grade, whereOf(p, c), sum, x, y, w, h, 255.f);
                fx::apply(p.effects, fxOf(p, c), sum, x, y, w, h, 255.f);
                if (mode) { for (size_t i = 0; i < sum.size(); i += 4) join_(&sum[i], &under[i], mode); return; }
                for (size_t i = 0; i < sum.size(); i += 4) { const float a = std::min(1.f, sum[i + 3] / 255.f) * keep; for (size_t k = 0; k < 4; ++k) sum[i + k] += under[i + k] * (1.f - a); }
            }
        } dye(sum, p, c, keep, x0, y0, x1, y1, alone, join);
        if (const auto shown = at < shot.videos.size() ? shot.videos[at] : nullptr) {
            const clip::Spot b = clip::spotIn(p.w, p.h, c.w, c.h);
            const yuv::Weights k = yuv::weights(shown->bt, shown->full);
            const float soft = static_cast<float>(shown->side() ? shown->h : shown->w) / std::max(1.f, b.w * p.frame.scale);
            for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
                float u, v, rgb[3];
                p.frame.invert(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, &u, &v);
                u -= b.x; v -= b.y;
                const auto in = [&](float d) { return std::max(0.f, std::min(1.f, d * p.frame.scale + 0.5f)); };
                const float a = in(std::min(u, b.w - u)) * in(std::min(v, b.h - v)) * p.opacity;
                if (a <= 0.f) continue;
                clip::colour(*shown, k, u / b.w, v / b.h, soft, rgb);
                float* d = &sum[(static_cast<size_t>(y - y0) * static_cast<size_t>(x1 - x0) + static_cast<size_t>(x - x0)) * 4];
                for (int i = 0; i < 4; ++i) d[i] = (i < 3 ? rgb[i] : 255.f) * a + d[i] * (1.f - a * keep);
            }
            continue;
        }
        if (p.written) {
            const text::Painted t = text::paint(p.words, p.look, p.letters, c.w, c.h, p.frame, w, h);
            for (int y = std::max(y0, t.y); y < std::min(y1, t.y + t.h); ++y) for (int x = std::max(x0, t.x); x < std::min(x1, t.x + t.w); ++x) {
                const uint8_t* q = &t.px[(static_cast<size_t>(y - t.y) * static_cast<size_t>(t.w) + static_cast<size_t>(x - t.x)) * 4];
                float* d = &sum[(static_cast<size_t>(y - y0) * static_cast<size_t>(x1 - x0) + static_cast<size_t>(x - x0)) * 4];
                const float a = static_cast<float>(q[3]) * p.opacity / 255.f;
                for (int i = 0; i < 4; ++i) d[i] = static_cast<float>(q[i]) * p.opacity + d[i] * (1.f - a * keep);
            }
            continue;
        }
        std::vector<float> part(n * 4, 0.f);
        if (const auto world = at < shot.worlds.size() ? shot.worlds[at] : nullptr) {
            scenery::Shot see = sightOf(p, c.w, c.h);
            see.frame = Xform::shift(static_cast<float>(-x0), static_cast<float>(-y0)).after(p.frame);
            const std::vector<uint8_t> px = [&] {
                std::vector<scenery::Pin> mine;
                for (const scenery::Pin& q : pins) if (q.host == at) mine.push_back(q);
                return scenery::paint(*world, see, x1 - x0, y1 - y0, mine);
            }();
            for (size_t i = 0; i < px.size(); ++i) part[i] = static_cast<float>(px[i]);
        }
        const bool styled = std::any_of(p.sheets.begin(), p.sheets.end(), [](const film::Sheet& s) { return !s.style.plain(); });
        if (styled) {
            std::vector<style::Leaf> list;
            const Xform to = Xform::shift(static_cast<float>(-x0), static_cast<float>(-y0));
            static const std::vector<dpaint::Item> nothing;
            for (const film::Sheet& s : p.sheets) {
                const auto items = shot.items.find(s.drawing);
                list.push_back(leafOf(items == shot.items.end() ? nothing : items->second, to.after(s.view), to.after(s.base), s.style, s.clip, s.opacity, x1 - x0, y1 - y0, s.skin));
            }
            style::Plane all(x1 - x0, y1 - y0);
            style::stack(list, all, [&](int x, int y) { return inside(p.frame, static_cast<float>(x + x0) + 0.5f, static_cast<float>(y + y0) + 0.5f) > 0.5f; });
            for (size_t i = 0; i < part.size(); ++i) part[i] = all.px[i] * 255.f;
        }
        for (const film::Sheet& s : p.sheets) {
            const auto items = shot.items.find(s.drawing);
            if (styled || items == shot.items.end()) continue;
            const Xform view = Xform::shift(static_cast<float>(-x0), static_cast<float>(-y0)).after(s.view);
            canvas::Layer L(x1 - x0, y1 - y0);
            dpaint::paintLoaded(L, items->second, &view);
            for (int y = 0; y < y1 - y0; ++y) for (int x = 0; x < x1 - x0; ++x) {
                const canvas::Tile* t = L.tile(x / canvas::kTile, y / canvas::kTile);
                if (!t) continue;
                const uint8_t* q = t->data() + ((y % canvas::kTile) * canvas::kTile + x % canvas::kTile) * 4;
                if (!q[3]) continue;
                float* d = &part[(static_cast<size_t>(y) * static_cast<size_t>(x1 - x0) + static_cast<size_t>(x)) * 4];
                const float k = static_cast<float>(s.opacity) / 100.f, a = static_cast<float>(q[3]) * k / 255.f;
                for (int i = 0; i < 4; ++i) d[i] = static_cast<float>(q[i]) * k + d[i] * (1.f - a);
            }
        }
        for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
            const size_t i = static_cast<size_t>(y - y0) * static_cast<size_t>(x1 - x0) + static_cast<size_t>(x - x0);
            if (part[i * 4 + 3] <= 0.f) continue;
            const float k = p.opacity * (p.whole ? 1.f : inside(p.frame, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f)), a = part[i * 4 + 3] * k / 255.f;
            for (size_t j = 0; j < 4; ++j) sum[i * 4 + j] = part[i * 4 + j] * k + sum[i * 4 + j] * (1.f - a * keep);
        }
    }
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        const size_t i = static_cast<size_t>(y - y0) * static_cast<size_t>(x1 - x0) + static_cast<size_t>(x - x0);
        const float k = shot.free ? 1.f : inside(c.view, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
        uint8_t* d = out + static_cast<size_t>(y) * static_cast<size_t>(stride) + static_cast<size_t>(x) * 4;
        for (size_t j = 0; j < 4; ++j) d[j] = static_cast<uint8_t>(std::max(0.f, std::min(255.f, sum[i * 4 + j] * k + static_cast<float>(d[j]) * (1.f - k) + 0.5f)));
    }
}

/** O fio que as pinta. */
class Studio {
public:
    Studio() = default;
    Studio(const Studio&) = delete;
    Studio& operator=(const Studio&) = delete;
    ~Studio() {
        {
            std::lock_guard<std::mutex> g(m_);
            quit_ = true;
        }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();
    }
    /** Pinta a capa de [S] e guarda-a em [path]. */
    void shoot(app::Session& S, const std::string& path) {
        auto scene = std::make_unique<Scene>(sceneOf(S));
        if (scene->w < 1) return;
        {
            std::lock_guard<std::mutex> g(m_);
            jobs_[path] = std::move(scene);
            if (!worker_.joinable()) worker_ = std::thread([this]() { loop(); });
        }
        wake_.notify_one();
    }
    /** Ficou pronta alguma desde a última pergunta? */
    bool finished() {
        std::lock_guard<std::mutex> g(m_);
        const bool d = done_;
        done_ = false;
        return d;
    }
    bool working() const {
        std::lock_guard<std::mutex> g(m_);
        return busy_ || !jobs_.empty();
    }
    void wait() {
        std::unique_lock<std::mutex> g(m_);
        idle_.wait(g, [this]() { return jobs_.empty() && !busy_; });
    }

private:
    void loop() {
        pool::solo();
        std::unique_lock<std::mutex> g(m_);
        for (;;) {
            wake_.wait(g, [this]() { return quit_ || !jobs_.empty(); });
            if (jobs_.empty()) return;
            const std::string path = jobs_.begin()->first;
            const std::unique_ptr<Scene> scene = std::move(jobs_.begin()->second);
            jobs_.erase(jobs_.begin());
            busy_ = true;
            g.unlock();
            save(path, paint(*scene));
            g.lock();
            busy_ = false;
            done_ = true;
            if (jobs_.empty()) idle_.notify_all();
        }
    }
    mutable std::mutex m_;
    std::condition_variable wake_, idle_;
    std::map<std::string, std::unique_ptr<Scene>> jobs_;
    bool busy_ = false, done_ = false, quit_ = false;
    std::thread worker_;
};

}  // namespace studio::cover
