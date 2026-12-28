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
    style::Style style;  // o aspeto da camada
    bool clip = false;   // presa à última que não o esteja
    Xform base;          // a folha, sem o movimento da camada
    bool operator==(const Sheet& o) const { return drawing == o.drawing && opacity == o.opacity && view == o.view && style == o.style && clip == o.clip && base == o.base; }
};
/** Um pedaço: os desenhos dele, de baixo para cima, dentro do seu quadro. */
struct Part {
    int64_t piece = 0;
    Xform frame;            // o quadro do pedaço no ecrã (tem a medida do filme)
    float opacity = 1.f;
    bool whole = false;     // o quadro dele é o do filme e não é transparente: não há nada para recortar
    std::vector<Sheet> sheets;
    int64_t file = -1, us = 0;  // ou um vídeo: que ficheiro, em que instante (us a contar da primeira imagem) e o tamanho dele
    int w = 0, h = 0;
    /** Pinta-se igual? (de que pedaço é não interessa) */
    bool operator==(const Part& o) const { return frame == o.frame && opacity == o.opacity && whole == o.whole && sheets == o.sheets && file == o.file && us == o.us; }
};
struct Scene {
    float w = 0.f, h = 0.f;  // o filme
    Xform view;              // do filme para o ecrã
    std::vector<Part> parts; // de baixo para cima
};

/** De amostras de som para microssegundos. */
inline int64_t microseconds(int64_t t) { return t * 125 / 6; }
inline int64_t samples(int64_t us) { return us * 6 / 125; }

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
        if (!a && p->kind != Video) continue;
        Part part;
        part.piece = p->id;
        const Xform place = placeAt(*p, t, s.w * 0.5f, s.h * 0.5f);
        part.frame = view.after(place);
        part.opacity = static_cast<float>(p->opacity) / 100.f * std::max(0.f, std::min(1.f, poseAt(*p, t).alpha));
        part.whole = place.identity() && part.opacity >= 1.f;
        if (part.opacity <= 0.f) continue;
        if (!a) {
            part.file = p->source; part.us = microseconds(sourceAt(*p, t)); part.w = p->video.w; part.h = p->video.h;
            s.parts.push_back(std::move(part));
            continue;
        }
        const int64_t frame = frameOf(*p, *a, fps, t);
        Xform sheet = field::onFrame(part.frame, field);
        if (!a->camera.empty()) sheet = sheet.after(motion::xformAt(a->camera, frame).inverse());
        const auto inked = [&](const pdoc::Layer& l) {
            const auto it = doc.drawings.find(pdoc::Doc::opacityAt(l, frame) > 0 ? a->drawingAt(l, frame) : -1);
            return it != doc.drawings.end() && !it->second.strokes.empty();
        };
        style::visible(a->layers, inked, [&](const pdoc::Layer& l, bool clip) {
            part.sheets.push_back({a->drawingAt(l, frame), pdoc::Doc::opacityAt(l, frame), l.move.empty() ? sheet : sheet.after(motion::xformAt(l.move, frame)), l.style, clip, sheet});
        });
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
            if (p.kind == Video) {  // o som que veio com ele, no mesmo sítio da imagem
                if (p.video.voice < 0 || p.speed != 1000) continue;
                pdoc::Clip c;
                const int64_t from = p.from - p.video.late, skip = std::max<int64_t>(0, -from);
                c.id = p.id; c.blob = p.video.voice; c.total = p.video.spoken; c.start = p.start + skip; c.from = from + skip;
                c.length = std::min(p.length - skip, c.total - c.from);
                c.volume = p.volume; c.fadeIn = p.fadeIn; c.fadeOut = p.fadeOut;
                if (c.length > 0) t.clips.push_back(c);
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
