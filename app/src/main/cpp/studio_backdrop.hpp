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
    Scene at(const pdoc::Doc& doc, const field::Field& page, int fps, int64_t frame, const Xform& view) const {
        Scene s;
        if (!shown || !any(doc)) return s;
        const field::Field field = screenOf(film_, page);
        const pdoc::Animation* const a = doc.animation(doc.number);
        if (!a) return s;
        const int64_t frames = grown(doc.number, *a, fps);
        int64_t t = 0;
        const Piece* const p = where(doc.number, sound::atFrame(std::min(frame, std::max<int64_t>(0, frames - 1)), fps), &t);
        if (!p) return s;
        if (frame >= frames) if (const int64_t on = beyond(*p, sound::atFrame(frame, fps)); on < last()) t = std::max(t, on);  // a animação já acabou, o cenário ainda não
        // da folha para o filme, tal como o filme a mostra; a vista da folha desfaz esse caminho
        const float cx = static_cast<float>(field.fw) * 0.5f, cy = static_cast<float>(field.fh) * 0.5f;
        const bool in = p->seat.on;  // plantado no cenário: desenha-se de frente, como quando lá foi posto, por onde quer que a câmara ande
        const Xform home = placeAt(*p, t, cx, cy), sheet = field::onFrame(in ? home : seenFrom(poseAt(film_.camera, t), cx, cy, p->depth).after(home), field);
        const Xform moved = a->camera.empty() ? sheet : sheet.after(motion::xformAt(a->camera, frame).inverse());
        s = sceneAt(film_, doc, page, fps, t, view.after(moved.inverse()));
        if (const int host = in ? hostOf(s.parts, film_, p->seat) : -1; host >= 0) {
            Part& q = s.parts[static_cast<size_t>(host)];
            q.turn = p->seat.turn; q.tilt = p->seat.tilt; q.walk = p->seat.walk; q.place = p->seat.at;
            const int64_t mine = q.piece;
            s.parts.erase(std::remove_if(s.parts.begin(), s.parts.end(), [&](const Part& o) { return o.piece != mine; }), s.parts.end());
        }
        s.parts.erase(std::remove_if(s.parts.begin(), s.parts.end(), [](const Part& q) { return q.world < 0; }), s.parts.end());
        return s;
    }

    /** Muda quando muda o filme. */
    uint64_t serial(const pdoc::Doc& doc) const { read(doc); return serial_; }
    /** Quantos frames há para mostrar: os da animação, e os que o cenário ainda tem depois dela. */
    int64_t frames(const pdoc::Doc& doc, int fps) const {
        const pdoc::Animation* const a = any(doc) ? doc.animation(doc.number) : nullptr;
        if (!a) return 0;
        const int64_t many = grown(doc.number, *a, fps);
        int64_t t = 0;
        const Piece* const p = where(doc.number, sound::atFrame(std::max<int64_t>(0, many - 1), fps), &t);
        return !p || last() <= p->start ? many : std::max(many, sound::frameAt(fromOf(*p) + toSource(last() - 1 - p->start, p->speed), fps) + 1);
    }
    /** Em que frames da animação calham os keyframes do cenário e os da câmara do filme. */
    std::vector<int64_t> marks(const pdoc::Doc& doc, int fps) const {
        std::vector<int64_t> out;
        const pdoc::Animation* const a = any(doc) ? doc.animation(doc.number) : nullptr;
        if (!a) return out;
        const int64_t many = grown(doc.number, *a, fps);
        int64_t was = 0;
        const Piece* const end = where(doc.number, sound::atFrame(std::max<int64_t>(0, many - 1), fps), &was);
        const auto mark = [&](int64_t t) {
            for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) {
                if ((p.kind != Animation && p.kind != Picture) || p.source != doc.number || t < p.start || (t >= p.end() && &p != end)) continue;
                const int64_t f = sound::frameAt(fromOf(p) + toSource(t - p.start, p.speed), fps);
                int64_t back = 0;
                if (f < 0 || (f < many ? where(doc.number, sound::atFrame(f, fps), &back) != &p : &p != end)) continue;
                out.push_back(f);
            }
        };
        const auto keys = [&](const Piece& p, int64_t from, int64_t to) { for (const motion::Key& k : p.move.keys) if (const int64_t t = timeOf(p, k.at); t >= from && t < to) mark(t); };
        for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) if (p.kind == World) keys(p, p.start, p.end());
        keys(film_.camera, 0, last());
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return out;
    }

private:
    /** A animação pode ter crescido desde que se saiu do Studio. Devolve quantos frames tem. */
    int64_t grown(int64_t number, const pdoc::Animation& a, int fps) const {
        const int64_t frames = a.length();
        follow(film_, number, frames > 1 ? sound::atFrame(frames, fps) : 0);
        return frames;
    }
    static int64_t fromOf(const Piece& p) { return p.kind == Animation ? p.from : 0; }
    static int64_t beyond(const Piece& p, int64_t from) { return p.start + toFilm(from - fromOf(p), p.speed); }
    /** Até quando há cenário. */
    int64_t last() const { int64_t t = 0; for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) if (p.kind == World) t = std::max(t, p.end()); return t; }
    void read(const pdoc::Doc& doc) const {
        if (doc.film == bytes_) return;
        bytes_ = doc.film;
        ++serial_;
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
    mutable uint64_t serial_ = 0;
    mutable bool solid_ = false;
};

}  // namespace studio::film
