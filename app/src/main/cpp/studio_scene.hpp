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
    bones::Ref skin;     // como os ossos dela dobram o desenho
    bool operator==(const Sheet& o) const { return drawing == o.drawing && opacity == o.opacity && view == o.view && style == o.style && clip == o.clip && base == o.base && bones::same(skin, o.skin); }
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
    bool mixed = false;     // dissolve-se com o de baixo: somam-se os dois, e só depois se põem por cima do resto
    bool plain = false;     // só uma cor, por cima do filme todo
    uint32_t rgb = 0;
    bool written = false;   // ou um texto: o que diz, com que aspeto e quantas letras já se vêem (-1 = todas)
    std::string words;
    text::Look look;
    int letters = -1;
    int64_t world = -1;     // ou um cenário 3D: que ficheiro, no instante [us], visto como se vê a folha que estiver em [place], de lado ([turn], [tilt])
    Xform place;
    float turn = 0.f, tilt = 0.f;
    motion::Walk walk;
    int host = -1;          // ou está dentro do cenário que é o pedaço [host], à distância [depth]; [place] é a vista do filme sem o 3D (studio_seat.hpp)
    int32_t depth = 0;
    Seat seat;
    bool loose = false;     // e o quadro dele não anda com a folha
    grade::Grade grade;     // a cor dele, e o grão deste instante
    uint32_t seed = 0;
    std::vector<fx::Live> effects;  // e os efeitos, com as contas deste instante
    int32_t mode = 0;       // como se mistura com o que está por baixo
    bool coat = false;      // não tem imagem: a cor e os efeitos são para tudo o que está por baixo
    bool cut = false;       // foi recortado ou tem máscara: já não enche o quadro dele
    bool dyed() const { return !grade.still() || !effects.empty(); }
    bool blank() const { return sheets.empty() && file < 0 && world < 0 && !plain && !written; }
    /** Pinta-se igual? (de que pedaço é não interessa) */
    bool operator==(const Part& o) const { return host == o.host && depth == o.depth && seat == o.seat && loose == o.loose && world == o.world && place == o.place && turn == o.turn && tilt == o.tilt && walk == o.walk && frame == o.frame && opacity == o.opacity && whole == o.whole && sheets == o.sheets && file == o.file && us == o.us && mixed == o.mixed && plain == o.plain && rgb == o.rgb && written == o.written && words == o.words && look == o.look && letters == o.letters && grade == o.grade && seed == o.seed && effects == o.effects && mode == o.mode && coat == o.coat && cut == o.cut; }
};
struct Scene {
    float w = 0.f, h = 0.f;  // o filme
    Xform view;              // do filme para o ecrã
    std::vector<Part> parts; // de baixo para cima
    Trimmed cut;             // o que se cortou de uma fotografia
    /** A parte do filme que se mostra: o que fica de fora dela não é do filme. */
    struct Window { Xform view; float w, h; };
    Window window() const { return cut.on ? Window{view.after(cut.out().inverse()), cut.w, cut.h} : Window{view, w, h}; }
};

/** De amostras de som para microssegundos. */
inline int64_t microseconds(int64_t t) { return t * 125 / 6; }
inline int64_t samples(int64_t us) { return us * 6 / 125; }

/** O frame da animação [a] que o pedaço mostra no instante [t]. */
inline int64_t frameOf(const Piece& p, const pdoc::Animation& a, int fps, int64_t t) {
    if (p.kind != Animation) return 0;
    return std::max<int64_t>(0, std::min<int64_t>(a.length() - 1, sound::frameAt(shownAt(p, t), fps)));
}

/** Em que cenário, dos que já lá estão por baixo, fica quem está plantado: no dele, noutro bocado do mesmo, ou no que houver; -1 = nenhum. */
inline int hostOf(const std::vector<Part>& below, const Film& f, const Seat& s) {
    int best = -1, rank = -1;
    int64_t file = -1;
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) if (p.id == s.world) file = p.source;
    for (size_t i = 0; s.on && i < below.size(); ++i) if (below[i].world >= 0) {
        const int r = below[i].piece == s.world ? 2 : below[i].world == file ? 1 : 0;
        if (r >= rank) { rank = r; best = static_cast<int>(i); }
    }
    return best;
}

/** A folha [sheet] num filme que tem o seu próprio formato: o quadro passa a ser o do filme, com o mesmo meio. */
inline field::Field screenOf(const Film& f, field::Field sheet) {
    if (f.w < 1 || f.h < 1) return sheet;
    sheet.fx += (sheet.fw - f.w) / 2; sheet.fy += (sheet.fh - f.h) / 2;
    sheet.fw = f.w; sheet.fh = f.h;
    return sheet;
}
inline Scene sceneAt(const Film& f, const pdoc::Doc& doc, const field::Field& page, int fps, int64_t t, const Xform& view) {
    const field::Field field = screenOf(f, page);
    Scene s;
    s.w = static_cast<float>(field.fw); s.h = static_cast<float>(field.fh);
    s.view = view;
    s.cut = f.cut;
    const float cx = s.w * 0.5f, cy = s.h * 0.5f;
    const motion::Pose cam = poseAt(f.camera, t);
    if (f.back >= 0) {  // o fundo do filme, por trás de tudo
        Part all;
        all.frame = view; all.plain = true; all.rgb = static_cast<uint32_t>(f.back);
        s.parts.push_back(std::move(all));
    }
    // [by]: para onde a passagem o leva; [fade]: quanto dele se vê; devolve se ficou alguma coisa
    const auto put = [&](const Piece* p, const Side& way, bool mixed) {
        const pdoc::Animation* a = p->kind == Animation || p->kind == Picture ? doc.animation(p->source) : nullptr;
        if (!a && p->kind != Video && p->kind != Text && p->kind != World && p->kind != Coat) return false;
        Part part;
        part.piece = p->id;
        part.grade = p->grade;
        if (grade::whole(p->grade, grade::Grain) > 0.f) part.seed = static_cast<uint32_t>(std::max<int64_t>(0, t) * grade::kGrainRate / kRate);
        if (!p->effects.empty()) part.effects = fx::liveOf(p->effects, static_cast<double>(t - p->start + toFilm(p->from, p->speed)) / static_cast<double>(kRate), static_cast<float>(static_cast<double>(sourceAt(*p, t)) / static_cast<double>(kStep)));
        part.mixed = mixed;
        part.mode = p->mode;
        float seen = 1.f;
        const int host = hostOf(s.parts, f, p->seat);
        Xform home = placeAt(*p, t, cx, cy);
        Side own;
        if (!p->lively.still()) {
            float mx, my;
            home.apply(cx, cy, &mx, &my);
            const double at = static_cast<double>(t - p->start) / static_cast<double>(kRate);
            const Lively& l = p->lively;
            loopAt(l, static_cast<float>(std::max(0., std::min(1., static_cast<double>(t - p->start) / static_cast<double>(std::max<int64_t>(1, p->length))))), at, mx, my, s.w, s.h, own);
            const int64_t in = l.come ? std::min(l.comeFor, l.go ? p->length * l.comeFor / (l.comeFor + l.goFor) : p->length) : 0, out = l.go ? std::min(l.goFor, p->length - std::min(in, p->length)) : 0;  // num pedaço curto dividem o tempo
            if (in > 0 && t < p->start + in) comeAt(l.come, static_cast<float>(static_cast<double>(std::max<int64_t>(0, t - p->start)) / static_cast<double>(in)), static_cast<float>(at), mx, my, s.w, s.h, own);
            if (out > 0 && t >= p->end() - out) comeAt(l.go, static_cast<float>(static_cast<double>(std::max<int64_t>(0, p->end() - 1 - t)) / static_cast<double>(out)), static_cast<float>(at), mx, my, s.w, s.h, own);
            part.effects.insert(part.effects.end(), own.fx.begin(), own.fx.end());
        }
        part.effects.insert(part.effects.end(), way.fx.begin(), way.fx.end());
        if (p->kind != World) home = own.by.after(home);  // um cenário enche sempre o filme: o que anda é o quadro dele
        const Xform by = p->kind == World ? way.by.after(own.by) : way.by, place = by.after(seenFrom(cam, cx, cy, host < 0 ? p->depth : 0, &seen).after(home));
        if (host >= 0) { part.host = host; part.seat = p->seat; part.depth = p->depth; part.place = view.after(seenFrom(cam, cx, cy, 0)); }
        if (!p->depths.empty()) seen = 1.f;  // cada camada tem a sua
        part.frame = view.after(place);
        {   // primeiro recorta-se, e os efeitos já são para o que ficou; numa camada de ajuste é o contrário: a forma diz onde eles se veem
            std::vector<fx::Live> cut;
            if (!p->crop.none()) { fx::Live l; l.kind = fx::kCropping; l.force = 1.f; l.more = {p->crop.l, p->crop.t, p->crop.r, p->crop.b}; cut.push_back(l); }
            if (p->mask.shape) { const Mask& m = p->mask; fx::Live l; l.kind = fx::kMasking; l.force = 1.f; l.time = static_cast<float>(m.shape); l.size = m.out ? 1.f : 0.f; l.more = {m.x, m.y, m.w, m.h, m.angle, static_cast<float>(m.soft * m.soft) * 0.6e-4f}; cut.push_back(l); }
            if (!p->warp.none()) {
                const warp::Net n = warp::netAt(p->warp, static_cast<float>(static_cast<double>(sourceAt(*p, t)) / static_cast<double>(kStep)));
                if (n != warp::Net{}) { fx::Live l; l.kind = fx::kFolding; l.force = 1.f; l.net.assign(n.begin(), n.end()); cut.push_back(l); }
            }
            part.cut = !cut.empty();
            part.effects.insert(p->kind == Coat ? part.effects.end() : part.effects.begin(), cut.begin(), cut.end());
        }
        part.opacity = static_cast<float>(p->opacity) / 100.f * std::max(0.f, std::min(1.f, poseAt(*p, t).alpha)) * way.fade * own.fade * seen;
        part.whole = place.identity() && part.opacity >= 1.f;
        if (part.opacity <= 0.f) return false;
        if (p->kind == World) {  // a câmara anda lá dentro: o quadro dele é sempre o do filme
            part.world = p->source; part.us = microseconds(shownAt(*p, t)); { const motion::Pose way = poseAt(*p, t); part.turn = p->turn + way.turn; part.walk = p->walk + way.walk; part.tilt = std::max(-kSteep, std::min(kSteep, p->tilt + way.tilt)); }
            part.place = seenFrom(cam, cx, cy, p->depth).after(home);
            part.frame = view.after(by);
            part.whole = by.identity() && part.opacity >= 1.f;
            s.parts.push_back(std::move(part));
            return true;
        }
        if (p->kind == Coat) {
            part.coat = true; part.mixed = false; part.mode = 0;
            part.frame = view; part.whole = false;
            if (part.dyed()) s.parts.push_back(std::move(part));
            return true;
        }
        if (p->kind == Text) {
            part.written = true; part.whole = false;
            part.words = p->name; part.look = p->look;
            if (p->look.typed) if (const int64_t n = sourceAt(*p, t) * text::kPerSecond / kRate + 1; n < text::lettersIn(p->name)) part.letters = static_cast<int>(n);
            s.parts.push_back(std::move(part));
            return true;
        }
        if (!a) {
            part.file = p->source; part.us = microseconds(shownAt(*p, t)); part.w = p->video.w; part.h = p->video.h;
            s.parts.push_back(std::move(part));
            return true;
        }
        const int64_t frame = frameOf(*p, *a, fps, t);
        const auto sheetAt = [&](const Xform& at) { const Xform x = field::onFrame(view.after(at), field); return a->camera.empty() ? x : x.after(motion::xformAt(a->camera, frame).inverse()); };
        Xform sheet = sheetAt(place);
        if ((!cam.still() || host >= 0) && home.identity()) {  // enche o filme: a câmara anda por cima da folha toda, também do que está desenhado fora do quadro
            part.frame = view.after(by);
            part.whole = by.identity() && part.opacity >= 1.f;
            part.loose = true;
        }
        bool tied = false;
        float left = 1.f;
        const auto inked = [&](const pdoc::Layer& l) {
            const auto it = doc.drawings.find(pdoc::Doc::opacityAt(l, frame) > 0 ? a->drawingAt(l, frame) : -1);
            return it != doc.drawings.end() && !it->second.strokes.empty();
        };
        style::visible(a->layers, inked, [&](const pdoc::Layer& l, bool clip) {
            if (!clip && host >= 0 && depthOf(*p, l.id) != part.depth) {  // cada distância é um cartão
                if (!part.sheets.empty()) { Part next = part; next.sheets.clear(); s.parts.push_back(std::move(part)); part = std::move(next); part.mixed = false; }
                part.depth = depthOf(*p, l.id);
            }
            if (!clip && host < 0 && !p->depths.empty()) sheet = sheetAt(by.after(seenFrom(cam, cx, cy, depthOf(*p, l.id), &left).after(home)));  // uma camada presa vai com a de baixo
            tied = tied || clip || !l.style.plain();
            part.sheets.push_back({a->drawingAt(l, frame), static_cast<int>(std::lround(static_cast<float>(pdoc::Doc::opacityAt(l, frame)) * left)), l.move.empty() ? sheet : sheet.after(motion::xformAt(l.move, frame)), l.style, clip, sheet, a->skinOf(l, static_cast<float>(frame))});
        });
        if (!tied) part.sheets.erase(std::remove_if(part.sheets.begin(), part.sheets.end(), [](const Sheet& q) { return q.opacity <= 0; }), part.sheets.end());
        s.parts.push_back(std::move(part));
        return true;
    };
    for (const Lane& l : f.lanes) {
        if (l.sound || l.hidden) continue;
        float u = 0.f;
        const int i = joinAt(l, t, &u);
        if (i < 0) {
            if (const Piece* p = pieceAt(l, t)) put(p, {}, false);
            continue;
        }
        // os dois vêem-se ao mesmo tempo: o que sai continua para lá do corte e o que entra começa antes dele, com o que houver aparado
        const Piece *a = &l.pieces[static_cast<size_t>(i) - 1], *b = &l.pieces[static_cast<size_t>(i)];
        if (a->kind == Coat || b->kind == Coat) { if (const Piece* p = pieceAt(l, t)) put(p, {}, false); continue; }  // uma camada de ajuste não tem o que passar
        const Cross c = crossAt(b->joint, u, u * static_cast<float>(2 * halfOf(l, static_cast<size_t>(i))) / static_cast<float>(kRate), s.w, s.h);
        if (c.under) { put(b, c.b, false); put(a, c.a, false); }
        else {
            const bool below = c.showA && put(a, c.a, false);
            if (c.showB) put(b, c.b, c.sum && below);
        }
        if (c.wash > 0.f) {
            Part all;
            all.piece = b->id; all.frame = view; all.plain = true; all.rgb = c.rgb; all.opacity = c.wash;
            s.parts.push_back(std::move(all));
        }
    }
    return s;
}

/** Junta o som [c] do pedaço [p], que começa no instante [lo] da fonte dele. Se a velocidade muda pelo caminho, vai aos bocadinhos, cada um à sua. */
inline void pour(const Piece& p, const pdoc::Clip& c, int64_t lo, std::vector<pdoc::Clip>* out) {
    if (!p.ramp.kind || c.length <= 0) { out->push_back(c); return; }
    constexpr int kBits = 64;
    const int64_t shown = toSource(p.length, p.speed), s0 = lo - p.from, s1 = s0 + toSource(c.length, p.speed);
    const int64_t begin = std::min(p.length, reached(p, s0)), end = s1 >= shown - 16 ? p.length : std::min(p.length, reached(p, s1));
    pdoc::Clip q = c;
    q.swell = {p.start, p.start + p.fadeIn, p.end() - p.fadeOut, p.end()};
    int64_t src = c.from;
    bool first = true;
    for (int64_t t = begin; t < end;) {
        const int64_t next = std::min(end, std::max(t + 1, (t * kBits / p.length + 1) * p.length / kBits + 1)), n = next - t;
        q.start = p.start + t; q.length = n; q.from = src;
        q.speed = static_cast<int32_t>(std::max<int64_t>(20, (c.from + passed(p, next) - s0 - src) * 1000 / n));
        const bool mine = p.kind == Sound || p.kind == Video;  // o que entra e sai já vai no conjunto
        q.fadeIn = first && !mine ? std::min(n, c.fadeIn) : 0; q.fadeOut = next >= end && !mine ? std::min(n - q.fadeIn, c.fadeOut) : 0;
        out->push_back(q);
        src += n * q.speed / 1000;
        t = next; first = false;
    }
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
                c.volume = p.volume; c.fadeIn = p.fadeIn; c.fadeOut = p.fadeOut; c.treat = p.voice; c.speed = p.speed;
                pour(p, c, p.from, &t.clips);
                continue;
            }
            if (p.kind == Video) {  // o som que veio com ele, no mesmo sítio da imagem
                if (p.video.voice < 0) continue;
                pdoc::Clip c;
                const int64_t from = p.from - p.video.late, skip = toFilm(std::max<int64_t>(0, -from), p.speed);
                c.id = p.id; c.blob = p.video.voice; c.total = p.video.spoken; c.start = p.start + skip; c.from = std::max<int64_t>(0, from); c.speed = p.speed;
                c.length = std::min(p.length - skip, toFilm(c.total - c.from, p.speed));
                c.volume = p.volume; c.fadeIn = p.fadeIn; c.fadeOut = p.fadeOut; c.treat = p.voice;
                if (c.length > 0) pour(p, c, p.from + std::max<int64_t>(0, -from), &t.clips);
                continue;
            }
            const pdoc::Animation* a = (p.kind == Animation || p.kind == Picture) && p.still < 0 ? doc.animation(p.source) : nullptr;
            if (!a) continue;
            for (const pdoc::Track& in : a->tracks) {
                pdoc::Track mine;
                mine.muted = in.muted || l.muted;
                mine.volume = in.volume;
                for (pdoc::Clip c : in.clips) {
                    const int64_t lo = std::max(c.start, p.from), hi = std::min(c.start + c.length, p.from + toSource(p.length, p.speed));
                    if (hi <= lo) continue;
                    if (lo > c.start) c.fadeIn = std::max<int64_t>(0, c.fadeIn - (lo - c.start));
                    if (hi < c.start + c.length) c.fadeOut = std::max<int64_t>(0, c.fadeOut - (c.start + c.length - hi));
                    c.from += lo - c.start;
                    c.start = p.start + toFilm(lo - p.from, p.speed);
                    c.length = toFilm(hi - lo, p.speed);
                    c.fadeIn = std::min(c.length, toFilm(c.fadeIn, p.speed)); c.fadeOut = std::min(c.length - c.fadeIn, toFilm(c.fadeOut, p.speed));
                    c.swell = {p.start, p.start + p.fadeIn, p.end() - p.fadeOut, p.end()};
                    c.speed = p.speed;
                    c.volume = c.volume * p.volume / 100;
                    pour(p, c, lo, &mine.clips);
                }
                if (!mine.clips.empty()) out.push_back(std::move(mine));
            }
        }
        if (!t.clips.empty()) out.push_back(std::move(t));
    }
    return out;
}

}  // namespace studio::film
