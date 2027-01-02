// "Nuvem e cópias", nas Definições: o que se vê e o que se toca. À esquerda o estado, o espaço e os dois interruptores; à direita os projetos, cada um com o
// seu estado. Tocar num projeto mostra as versões anteriores dele. Não decide nada: mostra o que a nuvem (cloud::Ferry) diz e passa-lhe o que se pede.
#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "studio_account.hpp"
#include "studio_cloud.hpp"
#include "studio_cover.hpp"
#include "studio_dthumb.hpp"
#include "studio_font.hpp"
#include "studio_lang.hpp"
#include "studio_painter.hpp"
#include "studio_signs.hpp"

namespace studio::cloud {

namespace theme = ui::theme;

class Pane {
public:
    using Box = ui::Box;
    using Painter = ui::Painter;
    enum class Key : int { None, Enter, Send, On, Mobile, More, Row, Back, Bring, Remove, Old, Revive, Empty, No, Yes, List };
    enum class Want : int { None, Account, Pro };

    Pane(const float& density, const font::Font& f) : density_(density), font_(f) {}
    Ferry* ferry = nullptr;                // nulo: esta versão não tem nuvem
    const shelf::Shelf* shelf = nullptr;   // as capas
    pro::Account* account = nullptr;
    bool calm = false;                     // o Android está sem animações

    /** Abre-se a página: começa na lista, e vê-se já o que há de novo. */
    void open() { page_ = Page::List; who_.clear(); scroll_ = speed_ = 0; ptr_ = -1; down_ = {}; covers_.clear(); fresh_ = true; if (ferry) ferry->nudge(); }
    void layout(const Box& b) { if (b.x != at_.x || b.y != at_.y || b.w != at_.w || b.h != at_.h) { at_ = b; covers_.clear(); } }
    Want take() { return std::exchange(want_, Want::None); }
    std::string takeTold() { return std::exchange(told_, std::string()); }
    bool moving() const { return ptr_ >= 0 || speed_ != 0 || easing_; }
    bool waiting() const { return signedIn() && ferry; }

    /** true = é preciso voltar a desenhar. */
    bool tick(int64_t t) {
        const float dt = static_cast<float>(std::max<int64_t>(0, std::min<int64_t>(50, t - last_)));
        last_ = t;
        bool again = std::exchange(fresh_, false);
        if (ferry && signedIn()) {
            if (const uint64_t l = ferry->look(); l != look_) { look_ = l; s_ = ferry->status(); again = true; if (page_ == Page::One && !item()) { page_ = Page::List; scroll_ = 0; } }
        }
        easing_ = false;
        const auto ease = [&](float* v, float to) { const float was = *v; *v = calm || std::fabs(to - *v) < 0.004f ? to : *v + (to - *v) * (1.f - std::exp(-dt / 70.f)); easing_ = easing_ || *v != to; again = again || *v != was; };
        ease(&on_, s_.on ? 1.f : 0.f);
        ease(&mobile_, s_.mobile ? 1.f : 0.f);
        ease(&level_, level());
        if (ptr_ < 0 && speed_ != 0) { scroll_ += speed_ * dt; speed_ *= std::exp(-dt / 260.f); if (std::fabs(speed_) < 0.02f * density_) speed_ = 0; if (clamp()) speed_ = 0; again = true; }
        if (signedIn() && s_.phase == Phase::Working && !calm) { spin_ += dt; again = easing_ = true; }
        return again;
    }
    /** O botão de voltar: true = ainda havia alguma coisa para fechar. */
    bool back() { if (page_ == Page::List) return false; page_ = Page::List; scroll_ = back_; speed_ = 0; fresh_ = true; return true; }

    /** [action]: 0 desce, 1 move, 2 sobe, 3 cancela. */
    void touch(int action, int id, float x, float y, int64_t t) {
        if (action == 0) {
            if (ptr_ >= 0) return;
            ptr_ = id; down_ = {}; x0_ = x; y0_ = ly_ = y; lt_ = t; drag_ = false; still_ = speed_ == 0; speed_ = 0;
            for (const Zone& z : zones()) if (z.box.has(x, y) && (!z.inside || list().has(x, y))) down_ = z;
            return;
        }
        if (id != ptr_ && action != 3) return;
        if (action == 1) {
            if (!drag_ && (down_.inside || down_.k == Key::List) && std::fabs(y - y0_) > dp(8)) { drag_ = true; ly_ = y; }
            if (drag_) {
                const float was = scroll_;
                scroll_ += ly_ - y;
                clamp();
                if (t > lt_) speed_ = speed_ * 0.4f + 0.6f * (scroll_ - was) / static_cast<float>(t - lt_);
                ly_ = y; lt_ = t;
            }
            return;
        }
        const Zone d = down_;
        ptr_ = -1; down_ = {};
        fresh_ = true;
        if (drag_) { if (action != 2 || t - lt_ > 80) speed_ = 0; return; }
        if (action != 2 || !d.box.has(x, y) || (d.inside && !still_)) return;
        act(d);
    }

    void draw(Painter& g) {
        if (!ferry || !account) { story(g, tr("Os projetos vão poder guardar-se na tua conta. Nesta versão ainda não está ligado."), at_.x, at_.y + dp(20), dp(14), std::min(dp(460), at_.w), theme::kSoft); return; }
        if (!signedIn()) { outside(g); return; }
        left(g);
        right(g);
    }

    /** Onde está um comando (para os testes). Uma linha escondida pelo rolar não tem lugar. */
    Box boxOf(Key k, const std::string& id = {}) const {
        for (const Zone& z : zones()) if (z.k == k && (id.empty() || z.id == id) && (!z.inside || (z.box.y >= list().y - 1 && z.box.y + z.box.h <= list().y + list().h + 1))) return z.box;
        return {};
    }
    /** O que se lê em cima, à esquerda (para os testes). */
    std::string headline() const { return state().head; }

private:
    enum class Page : int { List, One, Sure };
    struct Zone { Box box{}; Key k = Key::None; std::string id; int n = 0; bool inside = false; };  // [inside]: anda com a lista
    struct State { std::string head, more; uint32_t color; const char* icon; };

    static constexpr const char* kCloud = "M19.35 10.04C18.67 6.59 15.64 4 12 4 9.11 4 6.6 5.64 5.35 8.04 2.34 8.36 0 10.91 0 14c0 3.31 2.69 6 6 6h13c2.76 0 5-2.24 5-5 0-2.64-2.05-4.78-4.65-4.96z";
    static constexpr const char* kCloudDone = "M19.35 10.04C18.67 6.59 15.64 4 12 4 9.11 4 6.6 5.64 5.35 8.04 2.34 8.36 0 10.91 0 14c0 3.31 2.69 6 6 6h13c2.76 0 5-2.24 5-5 0-2.64-2.05-4.78-4.65-4.96zM10 17l-3.5-3.5 1.41-1.41L10 14.17 15.18 9l1.41 1.41L10 17z";
    static constexpr const char* kCloudUp = "M19.35 10.04C18.67 6.59 15.64 4 12 4 9.11 4 6.6 5.64 5.35 8.04 2.34 8.36 0 10.91 0 14c0 3.31 2.69 6 6 6h13c2.76 0 5-2.24 5-5 0-2.64-2.05-4.78-4.65-4.96zM14 13v4h-4v-4H7l5-5 5 5h-3z";
    static constexpr const char* kCloudDown = "M19.35 10.04C18.67 6.59 15.64 4 12 4 9.11 4 6.6 5.64 5.35 8.04 2.34 8.36 0 10.91 0 14c0 3.31 2.69 6 6 6h13c2.76 0 5-2.24 5-5 0-2.64-2.05-4.78-4.65-4.96zM17 13l-5 5-5-5h3V9h4v4h3z";
    static constexpr const char* kCloudOff = "M19.35 10.04C18.67 6.59 15.64 4 12 4c-1.48 0-2.85.43-4.01 1.17l1.46 1.46C10.21 6.23 11.08 6 12 6c3.04 0 5.5 2.46 5.5 5.5v.5H19c1.66 0 3 1.34 3 3 0 1.13-.64 2.11-1.56 2.62l1.45 1.45C23.16 18.16 24 16.68 24 15c0-2.64-2.05-4.78-4.65-4.96zM3 5.27l2.75 2.74C2.56 8.15 0 10.77 0 14c0 3.31 2.69 6 6 6h11.73l2 2L21 20.73 4.27 4 3 5.27zM7.73 10l8 8H6c-2.21 0-4-1.79-4-4s1.79-4 4-4h1.73z";
    static constexpr const char* kAlert = "M12 2C6.48 2 2 6.48 2 12s4.48 10 10 10 10-4.48 10-10S17.52 2 12 2zm1 15h-2v-2h2v2zm0-4h-2V7h2v6z";
    static constexpr const char* kBackArrow = "M20 11H7.83l5.59-5.59L12 4l-8 8 8 8 1.41-1.41L7.83 13H20v-2z";
    static constexpr const char* kClock = "M11.99 2C6.47 2 2 6.48 2 12s4.47 10 9.99 10C17.52 22 22 17.52 22 12S17.52 2 11.99 2zM12 20c-4.42 0-8-3.58-8-8s3.58-8 8-8 8 3.58 8 8-3.58 8-8 8zm.5-13H11v6l5.25 3.15.75-1.23-4.5-2.67z";

    float dp(float v) const { return v * density_; }
    bool signedIn() const { return account && account->signedIn(); }
    int64_t now() const { return ferry->clock(); }
    const Item* item() const { for (const Item& i : s_.items) if (i.id == who_) return &i; return nullptr; }
    float level() const { return s_.quota ? std::min(1.f, static_cast<float>(static_cast<double>(s_.used) / static_cast<double>(s_.quota))) : 0.f; }
    /** "0,4 MB", "35 MB", "1,2 GB": abaixo de 10 com uma casa, para vários projetos pequenos não parecerem todos do mesmo tamanho. */
    static std::string size(uint64_t b) {
        if (b == 0) return "0 MB";
        if (b >= 9950000) return shelf::weight(b);
        const uint64_t t = std::max<uint64_t>(1, (b + 50000) / 100000);
        return std::to_string(t / 10) + (t % 10 ? tr(",") + std::to_string(t % 10) : std::string()) + " MB";
    }
    static bool lacks(Mark m) { return m == Mark::Waiting || m == Mark::Failed || m == Mark::Full || m == Mark::Broken; }
    int owing() const { int n = 0; for (const Item& i : s_.items) n += lacks(i.mark) && i.here; return n; }

    // ---------- os sítios ----------
    float sideW() const { return std::min(dp(250), at_.w * 0.42f); }
    Box card() const { const float x = at_.x + sideW() + dp(20); return Box{x, at_.y - dp(34), at_.x + at_.w - x, at_.h + dp(34)}; }
    Box top() const { const Box c = card(); return Box{c.x, c.y, c.w, dp(42)}; }
    Box list() const { const Box c = card(); return Box{c.x, c.y + top().h, c.w, c.h - top().h - dp(4)}; }
    Box meter() const { return Box{at_.x, at_.y + dp(68), sideW(), dp(8)}; }
    Box switchBox(int i) const { return Box{at_.x, at_.y + dp(94) + static_cast<float>(i) * dp(42), sideW(), dp(40)}; }
    Box sendBox() const { return Box{at_.x, at_.y + at_.h - dp(46), sideW(), dp(44)}; }
    Box enterBox() const { const float w = std::min(dp(300), at_.w); return Box{at_.x + (at_.w - w) * 0.5f, at_.y + dp(132), w, dp(48)}; }
    static constexpr float kRow = 54.f, kHead = 36.f;
    Box small(const Box& r, float w) const { return Box{r.x + r.w - dp(w + 12), r.y + (r.h - dp(32)) * 0.5f, dp(w), dp(32)}; }

    /** As linhas da lista, de cima para baixo: os projetos, e depois os apagados com o título deles. */
    template <class Each> float rows(const Each& each) const {
        const Box l = list();
        float y = l.y - scroll_;
        if (page_ == Page::List) {
            bool bin = false;
            for (const Item& i : s_.items) {
                if (i.deleted && !bin) { bin = true; each(Box{l.x, y, l.w, dp(kHead)}, nullptr, -1); y += dp(kHead); }
                each(Box{l.x, y, l.w, dp(kRow)}, &i, -1);
                y += dp(kRow);
            }
        } else if (page_ == Page::One) {
            for (int k = 0; k < static_cast<int>(old_.size()); ++k) { each(Box{l.x, y + (away() ? dp(56) : 0.f), l.w, dp(kRow - 8)}, nullptr, k); y += dp(kRow - 8); }
            if (away()) y += dp(56);
        }
        return y + scroll_ - l.y;
    }
    bool away() const { const Item* i = item(); return i && !i->here && !i->deleted; }
    bool clamp() { const float most = std::max(0.f, rows([](const Box&, const Item*, int) {}) - list().h), was = scroll_; scroll_ = std::max(0.f, std::min(most, scroll_)); return scroll_ != was; }

    std::vector<Zone> zones() const {
        std::vector<Zone> z;
        if (!ferry || !account) return z;
        if (!signedIn()) { z.push_back({enterBox(), Key::Enter, {}, 0, false}); return z; }
        z.push_back({switchBox(0), Key::On, {}, 0, false});
        if (s_.on) z.push_back({switchBox(1), Key::Mobile, {}, 0, false});
        if (s_.on) z.push_back({sendBox(), more() ? Key::More : Key::Send, {}, 0, false});
        z.push_back({list(), Key::List, {}, 0, false});
        if (page_ != Page::List) z.push_back({Box{top().x, top().y, dp(48), top().h}, Key::Back, {}, 0, false});
        if (page_ == Page::Sure) { z.push_back({half(0), Key::No, {}, 0, false}); z.push_back({half(1), Key::Yes, {}, 0, false}); return z; }
        if (page_ == Page::One && away()) { const Box l = list(); z.push_back({Box{l.x + dp(12), l.y - scroll_ + dp(4), (l.w - dp(34)) * 0.5f, dp(42)}, Key::Bring, who_, 0, true}); z.push_back({Box{l.x + dp(22) + (l.w - dp(34)) * 0.5f, l.y - scroll_ + dp(4), (l.w - dp(34)) * 0.5f, dp(42)}, Key::Remove, who_, 0, true}); }
        rows([&](const Box& r, const Item* i, int k) {
            if (k >= 0) z.push_back({small(r, 78), Key::Old, who_, old_[static_cast<size_t>(k)].n, true});
            else if (!i) z.push_back({small(r, 90), Key::Empty, {}, 0, true});
            else if (i->deleted) z.push_back({small(r, 100), Key::Revive, i->id, 0, true});
            else z.push_back({r, Key::Row, i->id, 0, true});
        });
        return z;
    }
    Box half(int i) const { const Box l = list(); const float w = (l.w - dp(48 + 12)) * 0.5f; return Box{l.x + dp(24) + static_cast<float>(i) * (w + dp(12)), l.y + l.h - dp(64), w, dp(44)}; }
    /** Falta espaço e há para onde crescer: o botão passa a ser o de ver os planos. */
    bool more() const { return s_.full && !pro::on(); }

    void act(const Zone& d) {
        switch (d.k) {
            case Key::Enter: want_ = Want::Account; break;
            case Key::More: want_ = Want::Pro; break;
            case Key::Send: ferry->now(); told_ = owing() ? tr("A enviar…") : tr("A ver se há novidades…"); break;
            case Key::On: ferry->setOn(!s_.on); break;
            case Key::Mobile: ferry->setMobile(!s_.mobile); break;
            case Key::Row: who_ = d.id; page_ = Page::One; back_ = scroll_; scroll_ = 0; past(); break;
            case Key::Back: case Key::No: back(); break;
            case Key::Bring: ferry->bring(d.id); told_ = tr("A trazer da nuvem…"); back(); break;
            case Key::Remove: ferry->removeFar(d.id); told_ = tr("Fica 30 dias nos apagados"); back(); break;
            case Key::Old: ferry->bringVersion(d.id, d.n); told_ = tr("Vem como um projeto novo; o de agora fica como está"); back(); break;
            case Key::Revive: ferry->revive(d.id); break;
            case Key::Empty: page_ = Page::Sure; back_ = scroll_; break;
            case Key::Yes: ferry->emptyTrash(); page_ = Page::List; scroll_ = 0; break;
            default: break;
        }
        s_ = ferry ? ferry->status() : Status{};
    }
    /** As versões anteriores de quem está aberto: a de agora não conta. */
    void past() {
        old_.clear();
        if (const Item* i = item(); i && i->version > 0) for (const Version& v : ferry->versions(i->id)) if (v.n != i->version) old_.push_back(v);
    }

    // ---------- o que se lê ----------
    State state() const {
        const int owe = owing();
        const auto left = [&] { return owe == 1 ? tr("1 projeto por guardar") : lang::with(tr("% projetos por guardar"), owe); };
        switch (s_.phase) {
            case Phase::Off: return {tr("Desligada"), tr("O que já está na nuvem fica lá."), theme::kSoft, kCloudOff};
            case Phase::NoNet: return {tr("Sem internet"), owe ? left() : tr("Continua sozinha quando voltar."), theme::kSoft, kCloudOff};
            case Phase::Wifi: return {tr("À espera de Wi-Fi"), owe ? left() : tr("Não se gastam dados móveis."), theme::kSoft, kCloud};
            case Phase::Working: {
                for (const Item& i : s_.items) if (i.mark == Mark::Coming) return {tr("A trazer"), i.name, theme::kBlue, kCloudDown};
                for (const Item& i : s_.items) if (i.mark == Mark::Sending) return {tr("A guardar"), i.name, theme::kBlue, kCloudUp};
                return {tr("A guardar"), {}, theme::kBlue, kCloudUp};
            }
            default: break;
        }
        if (s_.full) { const int n = s_.count(Mark::Full); return {tr("Falta espaço"), n == 1 ? tr("1 projeto não cabe. Nada se apaga.") : lang::with(tr("% projetos não cabem. Nada se apaga."), n), theme::kDanger, kAlert}; }
        if (s_.phase == Phase::Failed || s_.count(Mark::Failed)) return {tr("Não se conseguiu guardar"), tr("Volta a tentar sozinha."), theme::kDanger, kAlert};
        if (s_.count(Mark::Broken)) return {tr("Um projeto não se consegue ler"), tr("Abre-o para o recuperar."), theme::kDanger, kAlert};
        if (owe) return {tr("Por guardar"), left(), theme::kSoft, kClock};
        return {tr("Tudo guardado"), s_.last ? shelf::ago(s_.last, now()) : std::string(), theme::kBlue, kCloudDone};
    }
    /** O estado de um projeto, numa linha. */
    std::pair<std::string, uint32_t> about(const Item& i) const {
        const std::string part = std::to_string(static_cast<int>(i.part * 100)) + "%";
        switch (i.mark) {
            case Mark::Kept: return {i.bytes ? tr("Guardado") + std::string(", ") + size(i.bytes) : std::string(tr("Guardado")), theme::kSoft};
            case Mark::Waiting: return {tr("Por guardar"), theme::kInk};
            case Mark::Sending: return {lang::with(tr("A guardar, %"), {part}), theme::kBlue};
            case Mark::Coming: return {lang::with(tr("A trazer, %"), {part}), theme::kBlue};
            case Mark::Failed: return {i.here ? tr("Não se conseguiu guardar") : tr("Não se conseguiu trazer"), theme::kDanger};
            case Mark::Full: return {tr("Não cabe na nuvem"), theme::kDanger};
            case Mark::Away: return {lang::with(tr("Só na nuvem, %"), {size(i.bytes)}), theme::kSoft};
            case Mark::Other: return {tr("De outra conta"), theme::kSoft};
            case Mark::Broken: return {tr("Não se consegue ler: abre-o"), theme::kDanger};
            default: return {std::string(), theme::kSoft};
        }
    }

    // ---------- desenhar ----------
    float fits(const std::string& t, float size, float room) const { return size * std::min(1.f, room / std::max(1.f, font_.width(t, size))); }
    /** O texto cortado com reticências, para um nome comprido não encolher as letras. */
    std::string cut(const std::string& t, float size, float room) const {
        if (font_.width(t, size) <= room) return t;
        std::string s = t;
        while (!s.empty() && font_.width(s + "…", size) > room) { s.pop_back(); while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back(); if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xC0) s.pop_back(); }
        return s + "…";
    }
    float story(Painter& g, const std::string& t, float x, float y, float size, float room, uint32_t ink, bool middle = false) const {
        std::string line;
        const auto put = [&] { if (line.empty()) return; g.text(font_, line, middle ? x + (room - font_.width(line, size)) * 0.5f : x, y, size, ink); y += size * 1.45f; line.clear(); };
        for (size_t a = 0; a < t.size();) {
            const size_t b = std::min(t.find(' ', a), t.size());
            const std::string word = t.substr(a, b - a), next = line.empty() ? word : line + " " + word;
            if (!line.empty() && font_.width(next, size) > room) { put(); line = word; } else line = next;
            a = b + 1;
        }
        put();
        return y;
    }
    void pill(Painter& g, Box b, bool down, uint32_t fill, const std::string& t, uint32_t ink, float size) const {
        if (down) b = b.inset(dp(1.5f));
        g.rrect(b, b.h * 0.5f, fill);
        const float ts = fits(t, size, b.w - dp(20));
        g.text(font_, t, b.x + (b.w - font_.width(t, ts)) * 0.5f, b.y + b.h * 0.5f + ts * 0.36f, ts, ink);
    }
    static uint32_t blend(uint32_t a, uint32_t b, float u) {
        uint32_t o = 0;
        for (int k = 0; k < 32; k += 8) { const float x = static_cast<float>(a >> k & 255), y = static_cast<float>(b >> k & 255); o |= static_cast<uint32_t>(x + (y - x) * u + 0.5f) << k; }
        return o;
    }
    bool held(Key k, const std::string& id = {}) const { return ptr_ >= 0 && !drag_ && down_.k == k && down_.id == id; }

    void outside(Painter& g) const {
        const float mid = at_.x + at_.w * 0.5f;
        g.icon(kCloudUp, Box{mid - dp(26), at_.y - dp(8), dp(52), dp(52)}, dp(52), theme::kBlue);
        story(g, tr("Entra na tua conta e os projetos guardam-se sozinhos. Onde entrares com a mesma conta, estão lá todos."), at_.x + at_.w * 0.5f - std::min(dp(400), at_.w) * 0.5f, at_.y + dp(74), dp(14), std::min(dp(400), at_.w), theme::kInk, true);
        pill(g, enterBox(), held(Key::Enter), held(Key::Enter) ? theme::kActive : theme::kBlue, tr("Entrar na conta"), theme::kWhite, dp(15));
    }
    void toggle(Painter& g, const Box& r, Key k, const std::string& name, float u) const {
        if (held(k)) g.rrect(Box{r.x - dp(10), r.y, r.w + dp(20), r.h}, r.h * 0.5f, theme::kPress);
        g.text(font_, name, r.x, r.y + r.h * 0.5f + dp(14) * 0.36f, fits(name, dp(14), r.w - dp(56)), theme::kInk);
        const Box t{r.x + r.w - dp(44), r.y + (r.h - dp(26)) * 0.5f, dp(44), dp(26)};
        g.rrect(t, t.h * 0.5f, blend(theme::kCell, theme::kBlue, u));
        g.circle(t.x + dp(13) + dp(18) * u, t.y + dp(13), dp(9.5f), theme::kWhite);
    }
    void left(Painter& g) const {
        const State s = state();
        g.icon(s.icon, Box{at_.x, at_.y - dp(1), dp(30), dp(30)}, dp(28), s.color);
        const float tx = at_.x + dp(40), room = sideW() - dp(40);
        g.text(font_, s.head, tx, at_.y + (s.more.empty() ? dp(20) : dp(12)), fits(s.head, dp(16.5f), room), theme::kStrong);
        if (!s.more.empty()) { const std::string m = font_.width(s.more, dp(12.5f)) > room * 1.25f ? cut(s.more, dp(12.5f), room) : s.more; g.text(font_, m, tx, at_.y + dp(30), fits(m, dp(12.5f), room), theme::kSoft); }
        const Box m = meter();
        const std::string space = s_.quota ? lang::with(tr("% de %"), {size(s_.used), size(s_.quota)}) : std::string(tr("A ver o espaço…"));
        g.text(font_, space, m.x, m.y - dp(8), dp(12.5f), theme::kInk);
        g.rrect(m, m.h * 0.5f, theme::kCell);
        if (level_ > 0) { g.clip(Box{m.x, m.y, std::max(m.h, m.w * level_), m.h}); g.rrect(Box{m.x, m.y, std::max(m.h, m.w * level_), m.h}, m.h * 0.5f, s_.full || level() > 0.97f ? theme::kDanger : theme::kBlue); g.unclip(); }
        toggle(g, switchBox(0), Key::On, tr("Guardar na nuvem"), on_);
        if (!s_.on) return;
        toggle(g, switchBox(1), Key::Mobile, tr("Usar dados móveis"), mobile_);
        const bool main = more() || owing() > 0;
        const Key k = more() ? Key::More : Key::Send;
        pill(g, sendBox(), held(k), held(k) ? theme::kActive : main ? theme::kBlue : theme::kCell, more() ? tr("Ver o Pro: 5 GB") : owing() ? tr("Guardar agora") : tr("Atualizar agora"), main && !held(k) ? theme::kWhite : theme::kStrong, dp(15));
    }
    void right(Painter& g) {
        const Box c = card(), t = top(), l = list();
        g.rrect(c, dp(theme::kPanel), theme::kPaper);
        if (page_ == Page::List) {
            g.text(font_, tr("Projetos"), t.x + dp(16), t.y + dp(27), dp(15), theme::kStrong);
            if (s_.items.empty()) story(g, tr("Ainda não há projetos. O primeiro que fizeres aparece aqui."), l.x + dp(16), l.y + dp(20), dp(13.5f), l.w - dp(32), theme::kSoft);
        } else {
            g.icon(kBackArrow, Box{t.x + dp(12), t.y, dp(22), t.h}, dp(20), held(Key::Back) ? theme::kAccent : theme::kInk);
            const Item* i = item();
            const std::string name = page_ == Page::Sure ? std::string(tr("Esvaziar os apagados?")) : i ? i->name : std::string();
            g.text(font_, cut(name, dp(15), t.w - dp(62)), t.x + dp(46), t.y + dp(27), dp(15), theme::kStrong);
        }
        if (page_ == Page::Sure) {
            int n = 0;
            uint64_t sum = 0;
            for (const Item& i : s_.items) if (i.deleted) { ++n; sum += i.bytes; }
            story(g, n == 1 ? lang::with(tr("Apaga-se 1 projeto da nuvem para sempre, e ficam livres %."), {size(sum)}) : lang::with(tr("Apagam-se % projetos da nuvem para sempre, e ficam livres %."), {std::to_string(n), size(sum)}), l.x + dp(24), l.y + dp(24), dp(14), l.w - dp(48), theme::kInk);
            pill(g, half(0), held(Key::No), held(Key::No) ? theme::kActive : theme::kCell, tr("Cancelar"), theme::kStrong, dp(15));
            pill(g, half(1), held(Key::Yes), theme::kDanger, tr("Apagar"), theme::kNight, dp(15));
            return;
        }
        if (page_ == Page::One) past();
        clamp();
        g.clip(l);
        if (page_ == Page::One) {
            if (away()) for (const Zone& z : zones()) {
                if (z.k == Key::Bring) pill(g, z.box, held(Key::Bring, z.id), held(Key::Bring, z.id) ? theme::kActive : theme::kBlue, tr("Trazer"), theme::kWhite, dp(14.5f));
                if (z.k == Key::Remove) pill(g, z.box, held(Key::Remove, z.id), held(Key::Remove, z.id) ? theme::kActive : theme::kCell, tr("Apagar da nuvem"), theme::kDanger, dp(14.5f));
            }
            const Item* one = item();
            if (one && one->mark == Mark::Full && old_.empty()) story(g, tr("Está guardado aqui, mas não cabe na nuvem. Para ganhar espaço, apaga projetos que já não queres e esvazia os apagados."), l.x + dp(16), l.y + dp(18) - scroll_, dp(13.5f), l.w - dp(32), theme::kInk);
            else if (old_.empty()) story(g, tr("Quando o mudares, as versões anteriores ficam aqui para as poderes trazer de volta."), l.x + dp(16), l.y + dp(away() ? 74 : 18) - scroll_, dp(13.5f), l.w - dp(32), theme::kSoft);
        }
        rows([&](const Box& r, const Item* i, int k) {
            if (r.y > l.y + l.h || r.y + r.h < l.y) return;
            if (k >= 0) {
                const Version& v = old_[static_cast<size_t>(k)];
                g.text(font_, shelf::ago(v.made, now()), r.x + dp(16), r.y + r.h * 0.5f - dp(2), dp(14), theme::kInk);
                g.text(font_, size(v.bytes), r.x + dp(16), r.y + r.h * 0.5f + dp(14), dp(11.5f), theme::kSoft);
                const bool d = ptr_ >= 0 && !drag_ && down_.k == Key::Old && down_.n == v.n;
                pill(g, small(r, 78), d, d ? theme::kActive : theme::kCell, tr("Trazer"), theme::kStrong, dp(13));
            } else if (!i) {
                g.text(font_, tr("Apagados"), r.x + dp(16), r.y + dp(24), dp(13), theme::kSoft);
                const Box b = small(r, 90);
                const std::string word = tr("Esvaziar");
                if (held(Key::Empty)) g.rrect(b, b.h * 0.5f, theme::kPress);
                g.text(font_, word, b.x + (b.w - font_.width(word, dp(13))) * 0.5f, r.y + dp(24), dp(13), theme::kDanger);
            } else line(g, r, *i);
        });
        g.unclip();
    }
    void line(Painter& g, const Box& r, const Item& i) {
        if (held(Key::Row, i.id)) g.rrect(Box{r.x + dp(6), r.y, r.w - dp(12), r.h}, dp(theme::kPanel), theme::kPress);
        const Box p{std::round(r.x + dp(16)), std::round(r.y + dp(8)), std::round(dp(60)), std::round(dp(38))};
        if (const Picture* pic = i.here ? picture(i.id, p) : nullptr) g.image(pic->rgba, pic->w, pic->h, Box{std::round(p.x + (p.w - static_cast<float>(pic->w)) * 0.5f), std::round(p.y + (p.h - static_cast<float>(pic->h)) * 0.5f), static_cast<float>(pic->w), static_cast<float>(pic->h)}, dp(theme::kCel));
        else {
            g.rrect(p, dp(theme::kCel), theme::kCell);
            g.icon(i.kind == "3d" ? ui::path::kCube : i.kind == "photo" ? ui::path::kImage : i.kind == "video" ? ui::path::kVideocam : ui::path::kBrush, p, dp(18), theme::kSoft);
        }
        const float x = p.x + p.w + dp(12);
        if (i.deleted) {
            const int days = std::max(1, 30 - static_cast<int>((now() - i.deleted) / 86400));
            const Box b = small(r, 100);
            const float room = b.x - x - dp(8);
            g.text(font_, cut(i.name, dp(14), room), x, r.y + dp(24), dp(14), theme::kInk);
            g.text(font_, days == 1 ? std::string(tr("Sai amanhã")) : lang::with(tr("Sai daqui a % dias"), days), x, r.y + dp(41), dp(11.5f), theme::kSoft);
            pill(g, b, held(Key::Revive, i.id), held(Key::Revive, i.id) ? theme::kActive : theme::kCell, tr("Recuperar"), theme::kStrong, dp(13));
            return;
        }
        const auto [text, color] = about(i);
        const float ix = r.x + r.w - dp(16 + 20), room = ix - x - dp(10);
        g.text(font_, cut(i.name, dp(14), room), x, r.y + dp(24), dp(14), theme::kStrong);
        g.text(font_, text, x, r.y + dp(41), fits(text, dp(11.5f), room), color);
        const Box b{ix, r.y + (r.h - dp(20)) * 0.5f, dp(20), dp(20)};
        if (i.mark == Mark::Sending || i.mark == Mark::Coming) {  // uma roda que se enche
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, rad = dp(8);
            const int n = 28, on = std::max(1, static_cast<int>(i.part * n + 0.5f)), turn = static_cast<int>(spin_ / 40.f);
            for (int k = 0; k < n; ++k) { const float a = static_cast<float>(k + turn) * 6.28318f / n - 1.5708f; g.circle(cx + std::cos(a) * rad, cy + std::sin(a) * rad, dp(1.3f), k < on ? theme::kBlue : theme::kCell); }
        } else if (i.mark != Mark::None && i.mark != Mark::Other) {
            const bool bad = i.mark == Mark::Failed || i.mark == Mark::Full || i.mark == Mark::Broken;
            g.icon(bad ? kAlert : i.mark == Mark::Kept ? kCloudDone : i.mark == Mark::Away ? kCloudDown : kClock, b, dp(20), bad ? theme::kDanger : i.mark == Mark::Waiting ? theme::kInk : theme::kSoft);
        }
    }

    struct Picture { int w = 0, h = 0; std::vector<uint8_t> rgba; };
    /** A capa do projeto, já do tamanho em que se vê. Lê-se uma vez. */
    const Picture* picture(const std::string& id, const Box& p) {
        auto it = covers_.find(id);
        if (it == covers_.end()) {
            Picture s;
            cover::Picture c;
            if (shelf && cover::load(shelf->cover(id), &c)) {
                const float k = std::min(p.w / static_cast<float>(c.w), p.h / static_cast<float>(c.h));
                s.w = std::max(1, static_cast<int>(static_cast<float>(c.w) * k)); s.h = std::max(1, static_cast<int>(static_cast<float>(c.h) * k));
                s.rgba.resize(static_cast<size_t>(s.w) * static_cast<size_t>(s.h) * 4);
                dthumb::downscale(c.rgba.data(), c.w, c.h, s.rgba.data(), s.w, s.h);
            }
            it = covers_.emplace(id, std::move(s)).first;
        }
        return it->second.w ? &it->second : nullptr;
    }

    const float& density_;
    const font::Font& font_;
    Box at_{};
    Status s_;
    uint64_t look_ = 0;
    Page page_ = Page::List;
    std::string who_, told_;
    std::vector<Version> old_;
    std::map<std::string, Picture> covers_;
    Want want_ = Want::None;
    Zone down_;
    int ptr_ = -1;
    bool drag_ = false, still_ = true, fresh_ = false, easing_ = false;
    float x0_ = 0, y0_ = 0, ly_ = 0, scroll_ = 0, speed_ = 0, back_ = 0, on_ = 1, mobile_ = 0, level_ = 0, spin_ = 0;
    int64_t last_ = 0, lt_ = 0;
};

}  // namespace studio::cloud
