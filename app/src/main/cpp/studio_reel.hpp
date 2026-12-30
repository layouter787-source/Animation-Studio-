// O filme do projeto aberto: onde se está, o que está escolhido, reproduzir, e mudar os pedaços com desfazer. Sem ecrã: quem o mostra é
// studio_suite.hpp. O filme grava-se dentro do projeto a cada mudança.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "studio_app.hpp"
#include "studio_clip.hpp"
#include "studio_cover.hpp"
#include "studio_film.hpp"
#include "studio_layers.hpp"
#include "studio_scene.hpp"
#include "studio_scenery.hpp"

namespace studio::film {

class Reel {
public:
    static constexpr int64_t kStill = kRate * 3;  // quanto dura uma imagem quando entra

    const Film& film() const { return film_; }
    int64_t length() const { return film_.length(); }
    int64_t needle() const { return needle_; }
    /** O instante que se vê: com a agulha no fim, o último. */
    int64_t shown() const { return std::max<int64_t>(0, std::min(needle_, length() - 1)); }
    void seek(int64_t t) { needle_ = std::max<int64_t>(0, std::min(t, length())); }
    /** A agulha noutro sítio enquanto se apara a primeira ponta: pode sair do filme. */
    void place(int64_t t) { needle_ = t; }
    bool playing() const { return playing_; }
    const Piece* piece(int64_t id) const { return pieceOf(const_cast<Film&>(film_), id); }
    const Piece* picked() const { return piece(chosen); }
    int64_t chosen = 0;
    bool still = false;      // é uma fotografia: cada faixa é uma camada (studio_layers.hpp), e o tempo não anda
    std::set<int64_t> more;  // os que se escolheram com ele; não vale se ele não estiver cá dentro
    /** Sobe sempre que o filme muda. */
    uint64_t revision() const { return revision_; }

    /** Entra-se no filme: lê-se do projeto, ou faz-se o primeiro, só com a animação que está aberta. As animações podem ter mudado entretanto. */
    void open(app::Session& S) {
        pdoc::Doc& doc = S.project()->doc;
        const bool other = serial_ != S.projectSerial();
        if (other) { undo_.clear(); redo_.clear(); needle_ = 0; chosen = 0; more.clear(); serial_ = S.projectSerial(); }
        held_ = playing_ = false;
        const bool known = !other || doc.film.empty() || decode(doc.film, &film_);  // um filme que não se percebe não serve para saber que vídeos sobram
        if (other) sure_ = known;
        if (other && (doc.film.empty() || !known)) {
            film_ = {};
            film_.lanes.resize(1);
            const auto kind = doc.meta.find("sector");
            if (kind == doc.meta.end() || (kind->second != "video" && kind->second != "photo")) film::insert(film_, 0, pieceFor(S, doc.number, 0));
            else if (kind->second == "video") film_.back = 0;  // um vídeo do setor de edição começa vazio, em fundo preto; uma foto, numa folha branca
        }
        if (other && known && still) {  // o que ficou dos retoques anteriores já não se desfaz: não vale a pena guardá-lo
            std::set<int64_t> used;
            for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) used.insert(p.source);
            S.sweep(used);
        }
        cover::shelve(S);
        clip::booth().folder = clip::booth(true).folder = clip::folderOf(S.project()->path());
        if (other && known) {
            std::set<int64_t> files;
            for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) if (p.kind == Video) files.insert(p.source);
            clip::tidy(clip::booth().folder, files);
        }
        S.keepMore = [this](std::set<uint64_t>& used) {
            blobs(film_, &used);
            for (const auto* steps : {&undo_, &redo_}) for (const Film& f : *steps) blobs(f, &used);
        };
        settled(S);
        if (chosen && !picked()) chosen = 0;
    }
    /** Sai-se: volta a ouvir-se a animação. */
    void close(app::Session& S) {
        play(S, false, 0);
        end(S, true);
        S.backdrop.piece = chosen;  // no Desenho, o 3D vê-se como neste pedaço; sem nenhum escolhido, como no que está na agulha
        if (!chosen) for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) if (p.kind == Animation && holds(p, shown())) S.backdrop.piece = p.id;
        clip::booth().clear();
        if (S.isOpen()) S.listen();
    }
    /** O projeto está gravado e vai fechar-se: já não se desfaz nada, e os vídeos que o filme não usa saem do disco. */
    void leave(app::Session& S) {
        if (!sure_ || serial_ != S.projectSerial()) return;
        clip::booth().clear();
        clip::booth(true).clear();
        std::set<int64_t> files;
        for (const Lane& l : film_.lanes) for (const Piece& p : l.pieces) if (p.kind == Video) files.insert(p.source);
        clip::tidy(clip::folderOf(S.project()->path()), files);
    }
    /** O projeto fechou. */
    void drop() { scenery::cabinet().clear(); clip::booth().clear(); clip::stills().clear(); film_ = {}; undo_.clear(); redo_.clear(); needle_ = 0; chosen = 0; more.clear(); serial_ = 0; held_ = playing_ = false; }

    // ---------- mudar ----------
    /** Daqui para trás já não se desfaz: uma fotografia nova começa com ela lá. */
    void anew() { undo_.clear(); redo_.clear(); }
    /** Uma mudança, num passo de desfazer. [how] devolve false se não deu. */
    bool edit(app::Session& S, const std::function<bool(Film&)>& how) {
        end(S, true);
        Film now = film_;
        if (!how(now)) return false;
        commit(S, std::move(now));
        return true;
    }
    /** Enquanto o dedo arrasta: vê-se logo, sempre a partir de como estava, e só conta em [end]. [same]: ainda é a última mudança a acertar-se, num só passo de desfazer. */
    bool preview(const std::function<bool(Film&)>& how, bool same = false) {
        if (!held_) { before_ = film_; held_ = true; same_ = same && canUndo(); }
        Film now = before_;
        if (!how(now)) return false;
        stretch(now);
        film_ = std::move(now);
        ++revision_;
        return true;
    }
    bool held() const { return held_; }
    const Film& before() const { return held_ ? before_ : film_; }
    void end(app::Session& S, bool keep) {
        if (!held_) return;
        held_ = false;
        Film now = std::move(film_);
        film_ = std::move(before_);
        ++revision_;
        if (keep && encode(now) != encode(film_)) commit(S, std::move(now), same_);
        same_ = false;
    }
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo(app::Session& S) { return step(S, undo_, redo_); }
    bool redo(app::Session& S) { return step(S, redo_, undo_); }

    /** Um pedaço com a animação [n], a entrar em [at]. */
    static Piece pieceFor(app::Session& S, int64_t n, int64_t at) {
        Piece p;
        p.id = S.freshId();
        p.source = n;
        p.start = at;
        p.total = totalOf(S, n);
        p.kind = p.total > 0 ? Animation : Picture;
        p.length = p.total > 0 ? p.total : kStill;
        return p;
    }
    static bool enter(Film& f, Piece p, bool over) {
        if (!over || f.lanes.empty() || f.lanes[0].pieces.empty()) return film::insert(f, 0, p);
        return film::insert(f, film::laneFor(f, p.kind, p.start, p.length), p);
    }
    field::Field screen(const app::Session& S) const { return screenOf(film_, S.field()); }
    /** Como entra o que se junta: direito e ao meio do que se vê. Uma fotografia já cortada e endireitada vê-se inclinada em relação à folha. */
    motion::Pose upright(const app::Session& S, float size = 1.f) const {
        motion::Pose p;
        p.scale = size;
        const Trimmed& c = film_.cut;
        if (!still || !c.on) return p;
        const field::Field f = screen(S);
        const float w = static_cast<float>(f.fw), h = static_cast<float>(f.fh);
        p.dx = c.x - w * 0.5f; p.dy = c.y - h * 0.5f; p.angle = c.angle;
        p.scale = size * std::min(c.w / std::max(1.f, w), c.h / std::max(1.f, h));
        return p;
    }
    /** Entra na faixa principal, junto à agulha, e fica escolhida. */
    /** [over]: por cima do resto, em vez de na faixa principal, e com o tamanho [size]. */
    bool add(app::Session& S, int64_t animation, bool over = false, float size = 1.f) {
        Piece p = pieceFor(S, animation, needle_);
        p.base = upright(S, size);
        if (!edit(S, [&](Film& f) { return still ? layers::put(f, p) : enter(f, p, over); })) return false;
        chosen = p.id;
        if (const Piece* q = picked()) seek(q->start);
        return true;
    }
    /** Um som, a começar na agulha. */
    bool add(app::Session& S, sound::Heard& h, const vocal::Recipe& voice = {}) {
        if (h.file.empty() || h.pcm->ready() < sound::kShortest) return false;
        Piece p;
        p.id = S.freshId();
        p.kind = Sound;
        p.name = h.name;
        p.start = needle_;
        p.length = p.total = h.pcm->ready();
        p.voice = voice;
        p.source = S.project()->keepFile(std::move(h.file));
        S.sound().put(p.source, h.pcm);
        if (!edit(S, [&](Film& f) { return film::insert(f, laneFor(f, Sound, p.start, p.length), p); })) return false;
        chosen = p.id;
        return true;
    }
    /** Um vídeo já guardado ao lado do projeto, com o som dele ([h], nulo se não tem). Entra como uma animação: na faixa principal, junto à agulha. */
    bool add(app::Session& S, const clip::Came& v, sound::Heard* h, bool over = false, float size = 1.f) {
        if (!v.ok || v.us < 1) return false;
        Piece p;
        p.id = S.freshId();
        p.kind = Video;
        p.base.scale = size;
        p.name = v.name;
        p.source = v.file;
        p.start = needle_;
        p.length = p.total = std::max(kLeast, samples(v.us));
        p.video.w = v.w; p.video.h = v.h; p.video.fps = v.fps;
        if (h && !h->file.empty() && h->pcm->ready() >= sound::kShortest) {
            p.video.spoken = h->pcm->ready();
            p.video.late = samples(h->late);
            p.video.voice = S.project()->keepFile(std::move(h->file));
            S.sound().put(p.video.voice, h->pcm);
        }
        if (!edit(S, [&](Film& f) { return enter(f, p, over); })) return false;
        chosen = p.id;
        if (const Piece* q = picked()) seek(q->start);
        return true;
    }
    /** Um cenário 3D, já aberto ([ready]). Fica por trás dos desenhos. */
    bool add(app::Session& S, const std::string& name, std::vector<uint8_t> file, std::shared_ptr<const scenery::Ready> ready) {
        if (!ready || file.empty()) return false;
        Piece p;
        p.id = S.freshId();
        p.kind = World;
        p.name = name;
        p.start = needle_;
        p.length = ready->length > 0.f ? std::max(kStill, static_cast<int64_t>(ready->length * static_cast<float>(kRate))) : kStill;
        p.source = S.project()->keepFile(std::move(file));
        scenery::cabinet().put(p.source, std::move(ready));
        if (!edit(S, [&](Film& f) { return film::behind(f, p); })) return false;
        chosen = p.id;
        if (const Piece* q = picked(); q && (needle_ < q->start || needle_ >= q->end())) seek(q->start);
        return true;
    }
    /** O som do vídeo escolhido passa a ser um pedaço de som, no mesmo instante. */
    bool part(app::Session& S) {
        const int64_t fresh = S.freshId();
        return edit(S, [&](Film& f) {
            Piece* p = pieceOf(f, chosen);
            if (!p || p->kind != Video || p->video.voice < 0) return false;
            const int64_t from = p->from - p->video.late, skip = toFilm(std::max<int64_t>(0, -from), p->speed);
            Piece q;
            q.id = fresh; q.kind = Sound; q.name = p->name; q.source = p->video.voice; q.total = p->video.spoken; q.speed = p->speed;
            q.start = p->start + skip; q.from = std::max<int64_t>(0, from); q.length = std::min(p->length - skip, toFilm(q.total - q.from, q.speed));
            q.volume = p->volume; q.voice = p->voice; q.fadeIn = p->fadeIn; q.fadeOut = p->fadeOut;
            p->video.voice = -1; p->voice = {};
            return q.length > 0 && film::insert(f, laneFor(f, Sound, q.start, q.length), q);
        });
    }
    /** O que está escolhido, com quem anda com ele: os outros que se escolheram ([more], se o contém) e os do mesmo grupo. */
    std::set<int64_t> picks() const {
        if (!chosen) return {};
        std::set<int64_t> ids{chosen};
        if (more.count(chosen)) ids.insert(more.begin(), more.end());
        return together(film_, ids);
    }
    bool several() const { return picks().size() > 1; }
    /** Junta [id] ao que está escolhido (com o grupo dele), ou tira-o. */
    void toggle(int64_t id) {
        const std::set<int64_t> with = together(film_, {id});
        more = picks();
        if (std::all_of(with.begin(), with.end(), [&](int64_t k) { return more.count(k) > 0; })) for (const int64_t k : with) more.erase(k);
        else more.insert(with.begin(), with.end());
        if (!more.count(chosen)) chosen = more.empty() ? 0 : *more.begin();
    }
    /** São todos do mesmo grupo? */
    bool grouped() const {
        const std::set<int64_t> ids = picks();
        const Piece* p = picked();
        return p && p->group && ids.size() > 1 && std::all_of(ids.begin(), ids.end(), [&](int64_t k) { const Piece* q = piece(k); return q && q->group == p->group; });
    }
    /** Agrupa os escolhidos, ou desfaz o grupo. */
    bool group(app::Session& S) {
        const std::set<int64_t> ids = picks();
        if (ids.size() < 2) return false;
        const int64_t to = grouped() ? 0 : S.freshId();
        if (!edit(S, [&](Film& f) { for (const int64_t k : ids) pieceOf(f, k)->group = to; return true; })) return false;
        more = ids;
        return true;
    }
    bool cut(app::Session& S) {
        const int64_t fresh = S.freshId();
        if (!edit(S, [&](Film& f) { return split(f, chosen, needle_, fresh); })) return false;
        chosen = fresh;
        return true;
    }
    /** Congela por três segundos o que o pedaço escolhido mostra na agulha. ([cx], [cy]): o meio do filme. */
    bool freeze(app::Session& S, float cx, float cy) {
        const int64_t fresh = S.freshId(), rest = S.freshId(), at = needle_;
        if (!edit(S, [&](Film& f) { return film::freeze(f, chosen, at, kRate * 3, fresh, rest, cx, cy); })) return false;
        chosen = fresh;
        if (const Piece* q = picked()) seek(q->start);
        return true;
    }
    /** Uma camada de ajuste por cima de tudo o que se vê, desde a agulha até ao fim do que lá está. */
    bool coat(app::Session& S) {
        Piece p;
        p.id = S.freshId();
        p.kind = Coat;
        p.start = needle_;
        p.length = std::max(kStill, length() - needle_);
        if (still) { if (!edit(S, [&](Film& f) { return layers::put(f, p, chosen); })) return false; chosen = p.id; return true; }
        if (!edit(S, [&](Film& f) {
            size_t top = 0;
            for (size_t i = 0; i < f.lanes.size(); ++i) if (!f.lanes[i].sound) top = i;
            if (f.lanes.empty()) return false;
            if (top > 0 && freeSpot(f.lanes[top], p.length, p.start) == p.start) return film::insert(f, top, p);
            f.lanes.insert(f.lanes.begin() + static_cast<std::ptrdiff_t>(top) + 1, Lane{});
            return film::insert(f, top + 1, p);
        })) return false;
        chosen = p.id;
        return true;
    }
    /** O vídeo que está na agulha: o de cima. */
    const Piece* video() const {
        const Piece* top = nullptr;
        for (const Lane& l : film_.lanes) if (!l.sound && !l.hidden) if (const Piece* p = pieceAt(l, shown()); p && p->kind == Video) top = p;
        return top;
    }
    /** Para se desenhar por cima do vídeo [id]: escolhe a animação que já lá está por cima, na agulha, ou põe uma em branco, do tamanho dele. false = não deu. */
    bool sketch(app::Session& S, int64_t id) {
        Where w;
        if (!find(film_, id, &w)) return false;
        const Piece v = film_.lanes[w.lane].pieces[w.at];
        if (!holds(v, shown())) seek(needle_ < v.start ? v.start : v.end() - 1);
        for (size_t l = w.lane + 1; l < film_.lanes.size(); ++l)
            if (!film_.lanes[l].sound && !film_.lanes[l].hidden) if (const Piece* p = pieceAt(film_.lanes[l], shown()); p && p->kind == Animation) { chosen = p->id; more.clear(); return true; }
        const int frames = static_cast<int>(sound::frameAt(v.length - 1, S.fps())) + 1;
        const int64_t n = S.newOverlay(frames);
        if (n < 0) return false;
        Piece p = pieceFor(S, n, v.start);
        p.kind = Animation;
        p.total = sound::atFrame(frames, S.fps());
        p.length = std::min(p.total, v.length);
        p.name = tr("Desenho");
        if (!edit(S, [&](Film& f) {
            size_t at = w.lane + 1;
            while (at < f.lanes.size() && !f.lanes[at].sound && freeSpot(f.lanes[at], p.length, p.start) != p.start) ++at;
            if (at >= f.lanes.size() || f.lanes[at].sound) f.lanes.insert(f.lanes.begin() + static_cast<std::ptrdiff_t>(at), Lane{});
            return film::insert(f, at, p);
        })) return false;
        chosen = p.id;
        more.clear();
        return true;
    }
    bool canCut() const { const Piece* p = picked(); return p && needle_ - p->start >= kLeast && p->end() - needle_ >= kLeast; }
    bool twice(app::Session& S) {
        if (still) {
            const int64_t fresh = S.freshId();
            const float step = static_cast<float>(std::min(screen(S).fw, screen(S).fh)) * 0.04f;
            if (!edit(S, [&](Film& f) { return layers::twice(f, chosen, fresh, step); })) return false;
            chosen = fresh;
            return true;
        }
        if (several()) {
            std::vector<int64_t> made;
            const std::set<int64_t> ids = picks();
            if (!edit(S, [&](Film& f) { return twiceAll(f, ids, [&] { return S.freshId(); }, &made); }) || made.empty()) return false;
            chosen = made[0];
            more = std::set<int64_t>(made.begin(), made.end());
            return true;
        }
        const int64_t fresh = S.freshId();
        if (!edit(S, [&](Film& f) { return duplicate(f, chosen, fresh); })) return false;
        chosen = fresh;
        return true;
    }
    /** Da faixa principal para cima dela, no mesmo instante, ou o contrário. */
    bool lift(app::Session& S) {
        return edit(S, [&](Film& f) {
            Where w;
            if (!find(f, chosen, &w) || f.lanes[w.lane].sound) return false;
            const Piece p = f.lanes[w.lane].pieces[w.at];
            return move(f, p.id, w.lane == 0 ? laneFor(f, p.kind, p.start, p.length) : 0, p.start);
        });
    }
    bool onMain() const { Where w; return find(film_, chosen, &w) && w.lane == 0; }
    bool erase(app::Session& S) {
        if (still) { if (!edit(S, [&](Film& f) { return layers::remove(f, chosen); })) return false; chosen = 0; return true; }
        if (!edit(S, [&](Film& f) { bool any = false; for (const int64_t k : picks()) any = film::remove(f, k) || any; return any; })) return false;
        chosen = 0;
        return true;
    }

    // ---------- reproduzir ----------
    /** [silent]: anda pelo relógio, sem som (a gravar uma voz, o altifalante entrava no microfone). */
    void play(app::Session& S, bool on, int64_t tMs, bool silent = false) {
        if (on == playing_) return;
        if (on) {
            end(S, true);
            if (length() < 1) return;
            if (needle_ >= length()) needle_ = 0;
            from_ = needle_; since_ = tMs;
            ear_ = !silent && S.sound().play(needle_, length() + kRate, tMs);  // com um segundo de silêncio: pára-se antes de dar a volta
        } else {
            S.sound().stop();
        }
        playing_ = on;
    }
    /** Ouve-se o filme com o som [blob] tal como veio; -1: como está no filme. Nada muda no projeto. */
    void hear(app::Session& S, int64_t blob) {
        Film f = film_;
        if (blob >= 0) for (Lane& l : f.lanes) for (Piece& p : l.pieces) if ((p.kind == Sound ? p.source : p.video.voice) == blob) p.voice = {};
        S.sound().changed(*S.project(), tracksOf(f, S.project()->doc), true);
    }
    /** true = vê-se outro frame. */
    bool tick(app::Session& S, int64_t tMs) {
        if (!playing_) return false;
        const int64_t was = needle_;
        const int64_t heard = ear_ ? S.sound().heard(tMs) : -1;
        if (heard < 0 && ear_) { ear_ = false; from_ = needle_; since_ = tMs; }
        needle_ = from_ + (heard >= 0 ? heard : (tMs - since_) * kRate / 1000);
        if (needle_ >= length()) { needle_ = length(); play(S, false, tMs); return true; }
        const int fps = moves(film_) || quickest(film_) > 0 ? rate(film_, S.fps()) : S.fps();
        return sound::frameAt(was, fps) != sound::frameAt(needle_, fps);
    }

    Scene scene(app::Session& S, int64_t t, const Xform& view) const { return sceneAt(film_, S.project()->doc, S.field(), S.fps(), t, view); }
    static int64_t totalOf(app::Session& S, int64_t n) {
        const pdoc::Animation* a = S.project()->doc.animation(n);
        const int64_t frames = a ? a->length() : 1;
        return frames > 1 ? sound::atFrame(frames, S.fps()) : 0;
    }

private:
    static constexpr size_t kSteps = 200;
    static void blobs(const Film& f, std::set<uint64_t>* used) {
        for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) {
            if ((p.kind == Sound || p.kind == World) && p.source >= 0) used->insert(static_cast<uint64_t>(p.source));
            if (p.kind == Video && p.video.voice >= 0) used->insert(static_cast<uint64_t>(p.video.voice));
        }
    }
    void commit(app::Session& S, Film now, bool same = false) {
        if (!same) undo_.push_back(film_);
        if (undo_.size() > kSteps) undo_.erase(undo_.begin());
        redo_.clear();
        film_ = std::move(now);
        settled(S);
    }
    bool step(app::Session& S, std::vector<Film>& from, std::vector<Film>& to) {
        end(S, true);
        if (from.empty()) return false;
        to.push_back(std::move(film_));
        film_ = std::move(from.back());
        from.pop_back();
        if (!picked()) chosen = 0;
        settled(S);
        return true;
    }
    /** O filme ficou como deve ser: acerta-se com as animações, arrumam-se as faixas, grava-se e refaz-se o som. */
    void settled(app::Session& S) {
        const pdoc::Doc& doc = S.project()->doc;
        doc.every([&](const pdoc::Animation& a) { follow(film_, a.number, totalOf(S, a.number)); });
        lanes(film_);
        stretch(film_);
        needle_ = std::max<int64_t>(0, std::min(needle_, length()));
        std::set<uint64_t> used;
        blobs(film_, &used);
        S.keepFilm(encode(film_), std::vector<int64_t>(used.begin(), used.end()));
        S.sound().changed(*S.project(), tracksOf(film_, doc));
        ++revision_;
    }

    Film film_, before_;
    std::vector<Film> undo_, redo_;
    int64_t needle_ = 0, from_ = 0, since_ = 0;
    bool sure_ = false;  // o filme que está no projeto percebeu-se todo
    uint64_t serial_ = 0, revision_ = 0;
    bool held_ = false, same_ = false, playing_ = false, ear_ = false;
};

}  // namespace studio::film
