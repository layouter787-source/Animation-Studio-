// O que se vê do filme num instante: que desenhos, de que pedaço, em que sítio do ecrã. É a mesma lista para a GPU, para a CPU e para
// exportar. E o que se ouve dele, em faixas de som. Só contas.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_field.hpp"
#include "studio_film.hpp"
#include "studio_motion.hpp"
#include "studio_pdoc.hpp"
#include "studio_sound.hpp"
#include "studio_xform.hpp"

namespace studio::film {

struct Sheet {
    int64_t drawing; int opacity; Xform view;
    bool operator==(const Sheet& o) const { return drawing == o.drawing && opacity == o.opacity && view == o.view; }
};
/** Um pedaço: os desenhos dele, de baixo para cima, dentro do seu quadro. */
struct Part {
    int64_t piece = 0;
    Xform frame;            // o quadro do pedaço no ecrã (tem a medida do filme)
    float opacity = 1.f;
    bool whole = false;     // o quadro dele é o do filme e não é transparente: não há nada para recortar
    std::vector<Sheet> sheets;
    /** Pinta-se igual? (de que pedaço é não interessa) */
    bool operator==(const Part& o) const { return frame == o.frame && opacity == o.opacity && whole == o.whole && sheets == o.sheets; }
};
struct Scene {
    float w = 0.f, h = 0.f;  // o filme
    Xform view;              // do filme para o ecrã
    std::vector<Part> parts; // de baixo para cima
};

/** O frame da animação [a] que o pedaço mostra no instante [t]. */
inline int64_t frameOf(const Piece& p, const pdoc::Animation& a, int fps, int64_t t) {
    if (p.kind != Animation) return 0;
    return std::max<int64_t>(0, std::min<int64_t>(a.length() - 1, sound::frameAt(sourceAt(p, t), fps)));
}

inline Scene sceneAt(const Film& f, const pdoc::Doc& doc, const field::Field& field, int fps, int64_t t, const Xform& view) {
    Scene s;
    s.w = static_cast<float>(field.fw); s.h = static_cast<float>(field.fh);
    s.view = view;
    for (const Piece* p : seenAt(f, t)) {
        const pdoc::Animation* a = p->kind == Animation || p->kind == Picture ? doc.animation(p->source) : nullptr;
        if (!a) continue;
        Part part;
        part.piece = p->id;
        const Xform place = placeAt(*p, t, s.w * 0.5f, s.h * 0.5f);
        part.frame = view.after(place);
        part.opacity = static_cast<float>(p->opacity) / 100.f * std::max(0.f, std::min(1.f, poseAt(*p, t).alpha));
        part.whole = place.identity() && part.opacity >= 1.f;
        if (part.opacity <= 0.f) continue;
        const int64_t frame = frameOf(*p, *a, fps, t);
        Xform sheet = field::onFrame(part.frame, field);
        if (!a->camera.empty()) sheet = sheet.after(motion::xformAt(a->camera, frame).inverse());
        for (const pdoc::Layer& l : a->layers) {
            const int op = pdoc::Doc::opacityAt(l, frame);
            const int64_t d = op > 0 ? a->drawingAt(l, frame) : -1;
            const auto it = doc.drawings.find(d);
            if (d < 0 || it == doc.drawings.end() || it->second.strokes.empty()) continue;
            part.sheets.push_back({d, op, l.move.empty() ? sheet : sheet.after(motion::xformAt(l.move, frame))});
        }
        s.parts.push_back(std::move(part));
    }
    return s;
}

/** O som do filme: o das faixas de som e o que vem dentro de cada animação, cortado à medida do pedaço. */
inline sound::Tracks tracksOf(const Film& f, const pdoc::Doc& doc) {
    sound::Tracks out;
    for (const Lane& l : f.lanes) {
        pdoc::Track t;
        t.muted = l.muted;
        for (const Piece& p : l.pieces) {
            if (p.kind == Sound) {
                pdoc::Clip c;
                c.id = p.id; c.blob = p.source; c.start = p.start; c.length = p.length; c.from = p.from; c.total = p.total;
                c.volume = p.volume; c.fadeIn = p.fadeIn; c.fadeOut = p.fadeOut;
                t.clips.push_back(c);
                continue;
            }
            const pdoc::Animation* a = p.kind == Animation || p.kind == Picture ? doc.animation(p.source) : nullptr;
            if (!a || p.speed != 1000) continue;
            for (const pdoc::Track& in : a->tracks) {
                pdoc::Track mine;
                mine.muted = in.muted || l.muted;
                mine.volume = in.volume;
                for (pdoc::Clip c : in.clips) {
                    const int64_t lo = std::max(c.start, p.from), hi = std::min(c.start + c.length, p.from + p.length);
                    if (hi <= lo) continue;
                    if (lo > c.start) c.fadeIn = std::max<int64_t>(0, c.fadeIn - (lo - c.start));
                    if (hi < c.start + c.length) c.fadeOut = std::max<int64_t>(0, c.fadeOut - (c.start + c.length - hi));
                    c.from += lo - c.start;
                    c.start = p.start + lo - p.from;
                    c.length = hi - lo;
                    c.volume = c.volume * p.volume / 100;
                    mine.clips.push_back(c);
                }
                if (!mine.clips.empty()) out.push_back(std::move(mine));
            }
        }
        if (!t.clips.empty()) out.push_back(std::move(t));
    }
    return out;
}

}  // namespace studio::film
