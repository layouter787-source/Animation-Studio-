// O 3D do filme visto do Desenho: por trás da folha, no sítio exato em que o filme o mostra em cada frame, para se saber onde está a cadeira
// em que a personagem se senta. Se por baixo da animação há um vídeo, vem o filme inteiro que lá está, com o som: é por cima dele que se desenha.
// É só para se ver e ouvir: não fica no desenho, nem sai quando se exporta a animação sozinha. Só contas.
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
        lined_ = filmed(doc);
        return solid_ || lined_;
    }
    /** Há um vídeo por baixo desta animação? */
    bool filmed(const pdoc::Doc& doc) const {
        read(doc);
        if (videos_) for (size_t l = 1; l < film_.lanes.size(); ++l) for (const Piece& p : film_.lanes[l].pieces) if (mine(p, doc.number) && over(l, p)) return true;
        return false;
    }
    /** O que se ouve enquanto se desenha: o som da animação e, por cima de um vídeo, o do filme, acertado com os frames dela. */
    sound::Tracks songs(const pdoc::Doc& doc, int fps) const {
        sound::Tracks out = doc.tracks;
        const pdoc::Animation* const a = shown && filmed(doc) ? doc.animation(doc.number) : nullptr;
        if (!a) return out;
        grown(doc.number, *a, fps);
        int64_t t = 0;
        const Piece* const p = where(doc.number, 0, &t);
        if (!p || p->ramp.kind || p->still >= 0) return out;
        Film rest = film_;  // o som dela já cá está
        for (Lane& l : rest.lanes) l.pieces.erase(std::remove_if(l.pieces.begin(), l.pieces.end(), [&](const Piece& q) { return mine(q, doc.number); }), l.pieces.end());
        const auto here = [&](int64_t at) { return fromOf(*p) + toSource(at - p->start, p->speed); };
        for (pdoc::Track& k : tracksOf(rest, doc)) {
            std::vector<pdoc::Clip> kept;
            for (pdoc::Clip c : k.clips) {
                int64_t from = here(c.start);
                const int64_t end = here(c.start + c.length);
                c.speed = static_cast<int32_t>(std::max<int64_t>(20, int64_t{c.speed} * 1000 / p->speed));
                c.fadeIn = toSource(c.fadeIn, p->speed); c.fadeOut = toSource(c.fadeOut, p->speed);
                if (c.swell.any()) c.swell = {here(c.swell.enter), here(c.swell.entered), here(c.swell.leave), here(c.swell.left)};
                if (from < 0) { c.from += -from * c.speed / 1000; c.fadeIn = std::max<int64_t>(0, c.fadeIn + from); from = 0; }
                c.start = from; c.length = end - from;
                if (c.length <= 0) continue;
                c.fadeIn = std::min(c.fadeIn, c.length); c.fadeOut = std::min(c.fadeOut, c.length - c.fadeIn);
                kept.push_back(c);
            }
            k.clips = std::move(kept);
            if (!k.clips.empty()) out.push_back(std::move(k));
        }
        return out;
    }
    /** O que se vê por trás da folha no frame [frame], com ela vista por [view]: só os cenários 3D ou, por cima de um vídeo, tudo o que está por baixo dela. */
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
        if (const size_t l = laneOf(*p); !in && l > 0 && over(l, *p)) return sceneAt(below(l), doc, page, fps, t, view.after(moved.inverse()));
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
        return !p || last() <= p->start ? many : std::max(many, sound::frameAt(fromOf(*p) + passed(*p, last() - 1 - p->start), fps) + 1);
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
                const int64_t f = sound::frameAt(fromOf(p) + passed(p, t - p.start), fps);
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
    static int64_t beyond(const Piece& p, int64_t from) { return p.start + reached(p, from - fromOf(p)); }
    static bool mine(const Piece& p, int64_t source) { return (p.kind == Animation || p.kind == Picture) && p.source == source; }
    size_t laneOf(const Piece& p) const { for (size_t l = 0; l < film_.lanes.size(); ++l) for (const Piece& q : film_.lanes[l].pieces) if (&q == &p) return l; return 0; }
    /** Na faixa [lane], este pedaço está por cima de algum vídeo? */
    bool over(size_t lane, const Piece& p) const {
        for (size_t l = 0; l < lane; ++l) if (!film_.lanes[l].hidden && !film_.lanes[l].sound) for (const Piece& q : film_.lanes[l].pieces) if (q.kind == Video && q.start < p.end() && q.end() > p.start) return true;
        return false;
    }
    /** O filme só com as faixas por baixo desta. */
    const Film& below(size_t lane) const {
        if (lowSerial_ != serial_ || low_.lanes.size() != lane) { low_ = film_; low_.lanes.resize(lane); lowSerial_ = serial_; }
        return low_;
    }
    /** Até quando há cenário ou vídeo. */
    int64_t last() const { int64_t t = 0; for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) if (p.kind == World || (p.kind == Video && lined_)) t = std::max(t, p.end()); return t; }
    void read(const pdoc::Doc& doc) const {
        if (doc.film == bytes_) return;
        bytes_ = doc.film;
        ++serial_;
        film_ = {};
        if (!bytes_.empty() && !decode(bytes_, &film_)) film_ = {};
        solid_ = videos_ = false;
        for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) { solid_ = solid_ || p.kind == World; videos_ = videos_ || p.kind == Video; }
    }
    /** O pedaço do filme que mostra o instante [from] da animação, e quando: de preferência aquele de onde se veio. */
    const Piece* where(int64_t source, int64_t from, int64_t* t) const {
        const Piece* best = nullptr;
        int rank = -1;
        for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) {
            if ((p.kind != Animation && p.kind != Picture) || p.source != source) continue;
            const int64_t at = p.start + (p.kind == Animation ? reached(p, from - p.from) : 0);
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
    mutable bool solid_ = false, videos_ = false, lined_ = false;  // [lined_]: a animação aberta está por cima de um vídeo
    mutable Film low_;
    mutable uint64_t lowSerial_ = 0;
};

}  // namespace studio::film
