// Quem esculpe: tem o barro de um objeto da cena, prepara-o noutro fio (para o ecrã nunca parar), faz os traços a partir da linha de vista, e devolve à
// cena o que mudou. Sem ecrã nem botões: esses são do studio_workshop.hpp.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "studio_maker.hpp"
#include "studio_remesh.hpp"
#include "studio_sculpt.hpp"

namespace studio::sculpt {

using maker::Thing;

class Sculptor {
public:
    /** Com quantas faces se começa numa peça simples, e entre que valores se pode refazer. */
    static constexpr int kStart = 24000, kLeast = 2000, kMost = 200000;
    /** O que se faz à peça antes de a pôr em barro. */
    enum class Make { Nothing, Remesh, Divide };

    ~Sculptor() { if (job_.valid()) job_.wait(); }
    bool on() const { return id_ != 0; }
    int64_t id() const { return id_; }
    bool ready() const { return clay_ != nullptr; }
    bool busy() const { return job_.valid(); }
    const Clay* clay() const { return clay_.get(); }
    Tip tip;

    /** Uma peça simples de mais para se lhe notar o pincel? */
    static bool simple(const Thing& t) { return t.soft > 0 || t.mirror != 0 || t.mesh->faces.size() < 1500; }
    void start(const Thing& t) {
        id_ = t.id;
        clay_.reset(); of_.reset();
        if (simple(t)) { if (t.mirror) tip.mirror = t.mirror; make(t, Make::Remesh, kStart); } else make(t, Make::Nothing, 0);
    }
    void stop() { id_ = 0; clay_.reset(); of_.reset(); stale_ = job_.valid(); stroke_ = false; }

    /** Refaz a malha com [faces] faces, ou parte cada face em quatro. */
    void make(const Thing& t, Make how, int faces) {
        if (job_.valid()) return;
        jobOf_ = t.mesh; stale_ = false;
        job_ = std::async(std::launch::async, [t, how, faces] { return work(t, how, faces); });
    }
    /** O objeto pode ter mudado por fora (desfazer): o barro acompanha. */
    void follow(const Thing& t) {
        if (job_.valid() || !on() || stroke_) return;
        if (clay_ && of_ == t.mesh && same(clay_->size(), t.place.size)) { if (mask_ != t.mask) { mask_ = t.mask; clay_->put(*t.mesh, bytes(t.mask)); } return; }
        if (clay_ && of_ && of_->faces.same(t.mesh->faces) && of_->at.size() == t.mesh->at.size() && same(clay_->size(), t.place.size)) { clay_->put(*t.mesh, bytes(t.mask)); of_ = t.mesh; mask_ = t.mask; return; }
        make(t, simple(t) ? Make::Remesh : Make::Nothing, kStart);
    }
    /** O que veio do outro fio: a peça nova, se a houver, é para pôr na cena com [keep], que devolve o objeto como ficou. true = há barro novo. */
    bool poll(const std::function<const Thing*(int64_t, const std::shared_ptr<const Mesh>&)>& keep, const std::function<const Thing*(int64_t)>& find) {
        if (!job_.valid() || job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
        Made m = job_.get();
        const Thing* t = on() ? find(id_) : nullptr;
        if (stale_ || !t || t->mesh != jobOf_) { jobOf_.reset(); return false; }
        jobOf_.reset();
        if (m.mesh) t = keep(id_, m.mesh);
        if (!t) return false;
        clay_ = std::move(m.clay);
        of_ = t->mesh; mask_ = t->mask;
        return true;
    }

    // ---------- os traços ----------
    /** O lugar do objeto sem o tamanho, que já está no barro. */
    static world::Mat seat(const Thing& t) { world::Place p = t.place; p.size = {1, 1, 1}; return p.matrix(); }
    bool look(const Thing& t, Vec from, Vec to, Hit* out) const {
        if (!clay_) return false;
        const world::Mat back = world::inverse(seat(t));
        return clay_->ray(back.point(from), world::unit(back.way(to)), out);
    }
    void begin(const Hit& h) { stroke_ = true; clay_->begin(tip, h); }
    void dab(const Hit& h) { clay_->dab(h); }
    /** [by]: quanto andou, no mundo. */
    void haul(const Thing& t, Vec by) { clay_->haul(world::inverse(seat(t)).way(by)); }
    bool stroking() const { return stroke_; }
    /** Acaba o traço. [keep]: o que fica na cena, já com a peça ou a máscara mudadas; falso = volta tudo atrás. */
    void end(const Thing& t, bool keep, const std::function<const Thing*(const Thing&)>& put) {
        if (!stroke_) return;
        stroke_ = false;
        if (!keep || !clay_->changed()) { if (clay_->changed()) clay_->put(*t.mesh, bytes(t.mask)); return; }
        Thing n = t;
        if (tip.brush == Brush::Mask) n.mask = std::make_shared<const std::vector<uint8_t>>(clay_->maskOut());
        else { auto m = std::make_shared<Mesh>(*t.mesh); m->at = clay_->out(); n.mesh = std::move(m); }
        if (const Thing* now = put(n)) { of_ = now->mesh; mask_ = now->mask; }
    }
    /** A máscara toda: tirar, ou trocar o que está protegido pelo que não está. */
    void mask(const Thing& t, bool turn, const std::function<const Thing*(const Thing&)>& put) {
        if (!clay_) return;
        if (turn) clay_->turnMask(); else clay_->mask(0.f);
        Thing n = t;
        if (clay_->anyMask()) n.mask = std::make_shared<const std::vector<uint8_t>>(clay_->maskOut()); else n.mask.reset();
        if (const Thing* now = put(n)) { of_ = now->mesh; mask_ = now->mask; }
    }

private:
    struct Made { std::shared_ptr<const Mesh> mesh; std::unique_ptr<Clay> clay; };
    static bool same(Vec a, Vec b) { return solid::length(a - b) < 1e-4f; }
    static std::vector<uint8_t> bytes(const std::shared_ptr<const std::vector<uint8_t>>& m) { return m ? *m : std::vector<uint8_t>(); }
    static Made work(const Thing& t, Make how, int faces) {
        Made o;
        const Vec s = t.place.size;
        if (how != Make::Nothing) {
            Mesh m = maker::shown(t);
            if (how == Make::Divide) m = solid::smoothed(m);
            else {
                if (t.round && t.soft == 0) for (int i = 0; i < 4 && m.faces.size() < 4000; ++i) m = solid::rounded(m);  // o que parecia redondo passa a sê-lo
                // no tamanho em que se vê, para os quadrados saírem quadrados
                Mesh big = m;
                for (Vec& v : big.at) v = {v.x * s.x, v.y * s.y, v.z * s.z};
                if (s.x * s.y * s.z < 0) for (solid::Face& f : big.faces) std::reverse(f.v.begin(), f.v.end());
                Mesh fresh = solid::remeshed(big, solid::cellFor(big, faces));
                if (fresh.faces.size() >= 200) {
                    for (Vec& v : fresh.at) v = {v.x / part(s.x), v.y / part(s.y), v.z / part(s.z)};
                    if (s.x * s.y * s.z < 0) for (solid::Face& f : fresh.faces) std::reverse(f.v.begin(), f.v.end());
                    m = std::move(fresh);
                } else while (m.faces.size() < static_cast<size_t>(faces) / 2) m = solid::smoothed(m, true);  // aberta (um plano): não tem dentro; partem-se as faces
            }
            o.mesh = std::make_shared<const Mesh>(std::move(m));
        }
        o.clay = std::make_unique<Clay>(o.mesh ? *o.mesh : *t.mesh, s, o.mesh ? std::vector<uint8_t>() : bytes(t.mask));
        return o;
    }
    static float part(float v) { return std::fabs(v) < 1e-4f ? (v < 0 ? -1e-4f : 1e-4f) : v; }

    int64_t id_ = 0;
    std::unique_ptr<Clay> clay_;
    std::shared_ptr<const Mesh> of_, jobOf_;                 // de que peça é o barro; e o que se está a preparar
    std::shared_ptr<const std::vector<uint8_t>> mask_;
    std::future<Made> job_;
    bool stale_ = false, stroke_ = false;
};

}  // namespace studio::sculpt
