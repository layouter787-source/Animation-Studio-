// O 3D do filme visto do Desenho: por trás da folha, no sítio exato em que o filme o mostra em cada frame, para se saber onde está a cadeira
// em que a personagem se senta. É só para se ver: não fica no desenho, nem sai quando se exporta a animação sozinha. Só contas.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

#include "studio_field.hpp"
#include "studio_film.hpp"
#include "studio_pdoc.hpp"
#include "studio_scene.hpp"
#include "studio_sound.hpp"
#include "studio_xform.hpp"

namespace studio::film {

class Backdrop {
public:
    bool shown = true;
    int64_t piece = 0;  // de onde se veio: a mesma animação pode estar em vários sítios do filme

    /** O filme tem cenários 3D? */
    bool any(const pdoc::Doc& doc) const {
        read(doc);
        return solid_;
    }
    /** O que se vê por trás da folha no frame [frame], com ela vista por [view]. */
    Scene at(const pdoc::Doc& doc, const field::Field& field, int fps, int64_t frame, const Xform& view) const {
        Scene s;
        if (!shown || !any(doc)) return s;
        const pdoc::Animation* const a = doc.animation(doc.number);
        if (!a) return s;
        const int64_t frames = a->length();
        follow(film_, doc.number, frames > 1 ? sound::atFrame(frames, fps) : 0);  // pode ter crescido desde que se saiu do Studio
        int64_t t = 0;
        const Piece* const p = where(doc.number, sound::atFrame(frame, fps), &t);
        if (!p) return s;
        // da folha para o filme, tal como o filme a mostra; a vista da folha desfaz esse caminho
        const float cx = static_cast<float>(field.fw) * 0.5f, cy = static_cast<float>(field.fh) * 0.5f;
        const bool in = p->seat.on;  // plantado no cenário: desenha-se de frente, como quando lá foi posto, por onde quer que a câmara ande
        const Xform home = placeAt(*p, t, cx, cy), sheet = field::onFrame(in ? home : seenFrom(poseAt(film_.camera, t), cx, cy, p->depth).after(home), field);
        const Xform moved = a->camera.empty() ? sheet : sheet.after(motion::xformAt(a->camera, frame).inverse());
        s = sceneAt(film_, doc, field, fps, t, view.after(moved.inverse()));
        if (const int host = in ? hostOf(s.parts, film_, p->seat) : -1; host >= 0) {
            Part& q = s.parts[static_cast<size_t>(host)];
            q.turn = p->seat.turn; q.tilt = p->seat.tilt; q.place = p->seat.at;
            const int64_t mine = q.piece;
            s.parts.erase(std::remove_if(s.parts.begin(), s.parts.end(), [&](const Part& o) { return o.piece != mine; }), s.parts.end());
        }
        s.parts.erase(std::remove_if(s.parts.begin(), s.parts.end(), [](const Part& q) { return q.world < 0; }), s.parts.end());
        return s;
    }

private:
    void read(const pdoc::Doc& doc) const {
        if (doc.film == bytes_) return;
        bytes_ = doc.film;
        film_ = {};
        if (!bytes_.empty() && !decode(bytes_, &film_)) film_ = {};
        solid_ = false;
        for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) solid_ = solid_ || p.kind == World;
    }
    /** O pedaço do filme que mostra o instante [from] da animação, e quando: de preferência aquele de onde se veio. */
    const Piece* where(int64_t source, int64_t from, int64_t* t) const {
        const Piece* best = nullptr;
        int rank = -1;
        for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) {
            if ((p.kind != Animation && p.kind != Picture) || p.source != source) continue;
            const int64_t at = p.start + (p.kind == Animation ? toFilm(from - p.from, p.speed) : 0);
            const int r = (at >= p.start && at < p.end() ? 2 : 0) + (p.id == piece ? 1 : 0);
            if (r <= rank) continue;
            rank = r;
            best = &p;
            *t = std::max(p.start, std::min(p.end() - 1, at));
        }
        return best;
    }

    mutable std::vector<uint8_t> bytes_;
    mutable Film film_;
    mutable bool solid_ = false;
};

}  // namespace studio::film
