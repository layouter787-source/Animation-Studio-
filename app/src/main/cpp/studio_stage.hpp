// O som do projeto aberto: que sons estão abertos, a mistura de agora, quem a toca e o relógio que ela dá à reprodução. E [Heard], um som
// que se está a importar. Sem Android: o altifalante liga-se por fora.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "studio_pstore.hpp"
#include "studio_sound.hpp"
#include "studio_vocal.hpp"

namespace studio::sound {

/** Os [bytes] num ficheiro temporário, que desaparece quando se fecha. */
inline Raw aside(const std::string& folder, const std::vector<uint8_t>& bytes) {
    std::string name = folder + "/ler-XXXXXX";
    const int fd = ::mkstemp(&name[0]);
    if (fd < 0) return {};
    ::unlink(name.c_str());
    Raw r(fd, 0, static_cast<int64_t>(bytes.size()));
    for (size_t at = 0; at < bytes.size();) {
        const ssize_t n = ::write(fd, bytes.data() + at, bytes.size() - at);
        if (n <= 0) return {};
        at += static_cast<size_t>(n);
    }
    return r;
}

/** Um som a chegar: o ficheiro tal como é e, a encher-se noutro fio, o que se ouve dele. */
struct Heard {
    std::string name;
    std::vector<uint8_t> file;
    std::shared_ptr<Pcm> pcm = std::make_shared<Pcm>();
    int64_t late = 0;               // o som de um vídeo pode começar um pouco depois da imagem
    int64_t about = 0;              // quanto deve durar (0 = não se sabe)
    std::atomic<bool> quit{false};  // desistiu-se
    /** Lê com [read] e abre. Demora. */
    bool open(const std::string& folder, const std::function<bool(std::vector<uint8_t>*)>& read) {
        if (quit || !read(&file) || file.empty()) return false;
        openInto(aside(folder, file), folder, pcm.get(), quit);
        return !quit && pcm->state() == Pcm::Open && pcm->ready() >= kShortest;
    }
};

/** Abre um som noutro fio. Desistir é imediato: o fio acaba sozinho e só depois se arruma. */
class Listener {
public:
    ~Listener() { finish(); }
    /** Desiste e espera que tudo pare. */
    void finish() { drop(); for (Job& j : all_) j.thread.join(); all_.clear(); }
    void start(std::shared_ptr<Heard> h, const std::string& folder, std::function<bool(std::vector<uint8_t>*)> read) {
        drop();
        now_ = std::move(h);
        auto end = std::make_shared<std::atomic<int>>(0);
        end_ = end;
        all_.push_back({std::thread([h = now_, folder, read = std::move(read), end] { *end = h->open(folder, read) ? 1 : 2; }), end});
    }
    void drop() {
        if (now_) now_->quit = true;
        now_.reset();
        for (size_t i = 0; i < all_.size();)
            if (*all_[i].end) { all_[i].thread.join(); all_.erase(all_.begin() + static_cast<std::ptrdiff_t>(i)); } else ++i;
    }
    bool active() const { return now_ != nullptr; }
    bool working() const { return now_ && !*end_; }
    bool good() const { return now_ && *end_ == 1; }
    Heard* heard() const { return now_.get(); }

private:
    struct Job { std::thread thread; std::shared_ptr<std::atomic<int>> end; };
    std::shared_ptr<Heard> now_;
    std::shared_ptr<std::atomic<int>> end_;
    std::vector<Job> all_;
};

class Stage {
public:
    ~Stage() { silence(); }
    /** Por onde se ouve. Nulo (ou nunca chamado): tudo funciona, mas calado. */
    void speaker(std::unique_ptr<Speaker> s) { silence(); if (s) player_ = std::make_unique<Player>(std::move(s)); }
    void silence() { on_ = chased_ = false; way_ = 0; player_.reset(); }
    /** Onde ficam os temporários. */
    std::string& folder() { return bank_.folder; }

    void close() { stop(); mix_.reset(); kitchen_.clear(); bank_.clear(); }
    /** As faixas mudaram (ou abriu-se o projeto): abre os sons que faltam e refaz a mistura. */
    void changed(const pstore::Project& P) { changed(P, P.doc.tracks); }
    /** O mesmo com outras faixas: as do filme, no modo Studio. [passing]: é só para ouvir um instante, e as vozes já tratadas ficam guardadas. */
    void changed(const pstore::Project& P, const Tracks& tracks, bool passing = false) {
        const auto open = [&](int64_t blob) { return bank_.get(blob, [&] { return raw(P, blob); }); };
        for (const Track& t : tracks) for (const Clip& c : t.clips) open(c.blob);  // também os calados: a onda desenha-se
        std::set<std::pair<int64_t, vocal::Recipe>> used;
        for (const Track& t : tracks) for (const Clip& c : t.clips) if (c.treat.any()) used.insert({c.blob, c.treat});
        if (!passing) kitchen_.keep(used);
        for (const auto& [blob, r] : used) kitchen_.get(blob, r, open(blob), bank_.folder);  // também as caladas: a onda desenha-se
        mix_ = std::make_shared<const Mix>(tracks, open, [&](const Clip& c) {
            const auto before = kitchen_.last(c.blob);
            return std::make_pair(kitchen_.get(c.blob, c.treat, open(c.blob), bank_.folder), before ? before : open(c.blob));
        });
        if ((on_ || chased_) && player_) player_->change(mix_);
    }
    void put(int64_t blob, std::shared_ptr<Pcm> p) { bank_.put(blob, std::move(p)); }
    std::shared_ptr<const Pcm> pcm(int64_t blob) const { return bank_.peek(blob); }
    /** O mesmo, com a voz tratada como se pediu; enquanto não está pronta, a que se ouve. */
    std::shared_ptr<const Pcm> pcm(int64_t blob, const vocal::Recipe& r) const {
        if (r.any()) { if (auto p = kitchen_.peek(blob, r); p && p->state() == Pcm::Open) return p; if (auto p = kitchen_.last(blob)) return p; }
        return pcm(blob);
    }
    /** Quanto já se tratou, de 0 a 1; 1 = está pronta, ou não há nada a tratar. */
    float treated(int64_t blob, const vocal::Recipe& r) const {
        const auto p = r.any() ? kitchen_.peek(blob, r) : nullptr;
        const auto raw = pcm(blob);
        return !p || !raw || p->state() != Pcm::Opening ? 1.f : std::min(0.99f, static_cast<float>(p->ready()) / static_cast<float>(std::max<int64_t>(1, raw->ready())));
    }
    /** Não se conseguiu tratar (não há espaço no telemóvel): ouve-se a original. */
    bool spoilt(int64_t blob, const vocal::Recipe& r) const { const auto p = r.any() ? kitchen_.peek(blob, r) : nullptr; return p && p->state() == Pcm::Broken; }
    /** O que se ouve agora; nulo se não há nada. */
    std::shared_ptr<const Mix> mix() const { return mix_ && !mix_->empty() ? mix_ : nullptr; }
    /** Ainda se está a abrir algum som? */
    bool working() const { return bank_.working() || kitchen_.working(); }

    /** Toca em roda a partir de [at]. false = não há nada que dê o ritmo. */
    bool play(int64_t at, int64_t round, int64_t tMs) {
        if (!player_ || !mix()) { stop(); return false; }
        on_ = true; chased_ = false; way_ = 0;
        from_ = at; round_ = std::max<int64_t>(1, round);
        base_ = last_ = 0;
        lost_ = 0;
        since_ = tMs;
        player_->play(mix_, at, round_);
        return true;
    }
    void stop() { if ((on_ || chased_) && player_) player_->stop(); on_ = chased_ = false; way_ = 0; }
    /** Quanto já se ouviu desde [play]; -1 = o som não anda, conta-se pelo relógio. */
    int64_t heard(int64_t tMs) {
        if (!on_ || !player_) return -1;
        if (player_->lost()) {  // mudou de altifalante (tiraram os auscultadores): continua no novo
            if (++lost_ > 5) { stop(); return -1; }
            base_ = last_;
            since_ = tMs;
            player_->play(mix_, (from_ + base_) % round_, round_);
            return last_;
        }
        const int64_t h = player_->heard();
        if (h < 0 || (h == 0 && tMs - since_ > kPatience)) { stop(); return -1; }
        return last_ = std::max(last_, base_ + h);
    }
    /** Os frames andam com o dedo, da agulha em [was] para [at]: ouve-se o que ela passa, como se tocasse a essa velocidade. */
    void chase(int64_t was, int64_t at, int64_t tMs) {
        if (on_) return;
        if (at != was) { way_ = at > was ? 1 : -1; movedMs_ = tMs; }
        if (chased_) { player_->aim(at); return; }
        if (at == was || !player_ || !mix()) return;
        chased_ = true;
        player_->chase(mix_, was);
        player_->aim(at);
    }
    /** A chamar sempre: pouco depois de a agulha parar, cala-se. Devolve para que lado ela anda (0 = parada). */
    int calm(int64_t tMs) {
        if (way_ && tMs - movedMs_ > kCalm) { way_ = 0; if (std::exchange(chased_, false) && player_) player_->stop(); }
        return way_;
    }
    /** Um som sozinho, do princípio ao fim, para o conhecer: não é o do projeto. */
    void sample(std::shared_ptr<const Pcm> p) {
        if (on_ || !p || p->ready() < 1) return;
        chased_ = false; way_ = 0;
        Track t;
        Clip c;
        c.length = c.total = p->ready();
        t.clips.push_back(c);
        sampled_ = p->ready();
        const auto mix = std::make_shared<const Mix>(Tracks{t}, [&](int64_t) { return p; });
        if (player_) player_->play(mix, 0, 0, sampled_);
        alone_ = player_ != nullptr;
    }
    /** Ainda se está a ouvir esse som? */
    bool sampling() const { return alone_ && player_ && !on_ && player_->heard() >= 0 && player_->heard() < sampled_; }
    /** Cala-o. */
    void hush() { if (std::exchange(alone_, false) && player_ && !on_) player_->stop(); }
    /** Um bocadinho, para ouvir onde se está. */
    void snip(int64_t at, int64_t length) { if (!on_ && player_ && mix()) { chased_ = false; way_ = 0; player_->play(mix_, at, 0, length); } }

private:
    static constexpr int64_t kCalm = 220;
    static constexpr int64_t kPatience = 900;  // quanto se espera por um altifalante que não começa
    Raw raw(const pstore::Project& P, int64_t blob) const {
        uint64_t off = 0;
        uint32_t len = 0;
        const std::vector<uint8_t>* staged = nullptr;
        if (!P.whereIs(blob, &off, &len, &staged)) return {};
        if (staged) return aside(bank_.folder, *staged);
        return Raw(::open(P.path().c_str(), O_RDONLY | O_CLOEXEC), static_cast<int64_t>(off), static_cast<int64_t>(len));
    }
    bool alone_ = false;       // está-se a ouvir um som sozinho
    int64_t sampled_ = 0;
    Bank bank_;
    vocal::Kitchen kitchen_;   // depois do [bank_]: acaba antes dele
    std::shared_ptr<const Mix> mix_;
    std::unique_ptr<Player> player_;
    bool on_ = false, chased_ = false;
    int way_ = 0;
    int64_t movedMs_ = 0;
    int lost_ = 0;
    int64_t from_ = 0, round_ = 1, base_ = 0, last_ = 0, since_ = 0;
};

/** Onde acaba o último som. */
inline int64_t endOf(const Tracks& tracks) {
    int64_t e = 0;
    for (const Track& t : tracks) if (!t.clips.empty()) e = std::max(e, t.clips.back().start + t.clips.back().length);
    return e;
}

}  // namespace studio::sound
