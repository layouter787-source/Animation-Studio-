// O balcão do Pro: escolher como pagar, pagar sem sair da app, escrever uma chave, e o que se vê depois de a ter.
// A página do pagamento é a única coisa que não se desenha aqui: o navegador (Browser) ocupa o retângulo que lhe damos, por baixo da nossa barra.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "studio_lang.hpp"
#include "studio_painter.hpp"
#include "studio_pro.hpp"
#include "studio_signs.hpp"
#include "studio_till.hpp"
#include "studio_typing.hpp"

namespace studio::counter {

using ui::Box;
using ui::Painter;
namespace theme = ui::theme;

/** O navegador embutido. Só existe na versão que tem loja. */
struct Browser {
    struct View {
        bool on = false;      // aberto
        bool ready = false;   // já há alguma coisa para ver
        bool behind = false;  // há uma página para onde voltar
        int load = 0;         // 0 a 100
        std::string url, text;
    };
    virtual ~Browser() = default;
    /** [upright]: põe o ecrã ao alto enquanto está aberto. */
    virtual void open(const std::string& url, const Box& at, uint32_t back, bool upright) = 0;
    virtual void place(const Box& at) = 0;
    virtual void shut() = 0;
    virtual void back() = 0;
    virtual void reload() = 0;
    virtual View look() = 0;
};

enum class Act : int { None, Leave, Plan, Buy, HaveKey, Key, Clear, Paste, Activate, Manage, Release, Peek, Done, Shut, Behind, Again, Retry };
struct Hit { Act a = Act::None; int i = 0; bool operator==(const Hit& o) const { return a == o.a && i == o.i; } };
struct Zone { Box box; Hit hit; };

class Counter {
public:
    enum class Stage : int { Offer, Key, Pay, Mine, Desk };
    static constexpr int64_t kPop = 420, kSlow = 25000;

    pro::Keeper* licence = nullptr;
    pro::Till till;
    Browser* browser = nullptr;  // nulo: nesta versão não se compra nada
    std::function<void()> paste;

    Counter(const float& density, const font::Font& f) : density_(density), font_(f) {}

    void layout(int w, int h) { w_ = static_cast<float>(w); h_ = static_cast<float>(h); if (browsing() && browser) browser->place(webBox()); }
    void open() {
        stage_ = home();
        note_.clear(); bad_ = typing_ = peek_ = bought_ = false;
        ptr_ = -1; down_ = {};
        if (key_.empty() && licence && !pro::on()) key_ = licence->licence().key;  // uma que deixou de valer: basta confirmá-la
    }
    Stage stage() const { return stage_; }
    const std::string& key() const { return key_; }
    const std::string& note() const { return note_; }
    int plan() const { return plan_; }
    bool browsing() const { return stage_ == Stage::Pay || stage_ == Stage::Desk; }
    typing::Field* typing() { return typing_ ? &field_ : nullptr; }
    void endTyping() {
        if (!typing_) return;
        typing_ = false;
        const std::string v = field_.value(), k = pro::keyIn(v);
        key_ = k.empty() ? v : k;
        if (!k.empty()) activate();
        else if (!v.empty()) say(tr("Esta chave não está completa"), true);
    }
    /** O que se colou. */
    void pasted(const std::string& text) {
        if (stage_ != Stage::Key) return;
        const std::string k = pro::keyIn(text);
        if (k.empty()) { say(tr("Não há nenhuma chave copiada"), true); return; }
        typing_ = false;
        key_ = k;
        activate();
    }
    /** O que se passou com a licença. */
    void told(pro::News n) {
        if (n == pro::News::None) return;
        if (n == pro::News::On) {
            key_.clear(); note_.clear();
            if (!browsing()) { stage_ = Stage::Mine; popAt_ = last_; }
            return;
        }
        if (n == pro::News::Off) { if (key_.empty()) key_ = was_; bought_ = false; stage_ = Stage::Key; say(tr("O Pro saiu deste telemóvel. Guarda a chave para outro."), false); return; }
        if (stage_ == Stage::Mine && !pro::on()) { stage_ = Stage::Key; if (licence) key_ = licence->licence().key; }
        say(words(n), true);
    }
    static const char* words(pro::News n) {
        switch (n) {
            case pro::News::On: return tr("Pro ativo neste telemóvel");
            case pro::News::Off: return tr("O Pro saiu deste telemóvel");
            case pro::News::Unknown: return tr("Esta chave não existe: confirma se está completa");
            case pro::News::Revoked: return tr("Esta chave já não vale neste telemóvel");
            case pro::News::Expired: return tr("Esta chave já acabou");
            case pro::News::Full: return tr("Esta chave já está em todos os telemóveis que pode: retira-a de um deles");
            case pro::News::NoNet: return tr("Sem internet: liga-te e tenta outra vez");
            case pro::News::Later: return tr("A loja não respondeu: tenta daqui a pouco");
            default: return "";
        }
    }

    bool tick(int64_t t) {
        const bool was = spinning();
        last_ = t;
        bool redraw = false;
        if (browsing() && browser) {
            const Browser::View v = browser->look();
            redraw = v.on != view_.on || v.ready != view_.ready || v.behind != view_.behind || v.load != view_.load || pro::hostOf(v.url) != pro::hostOf(view_.url);
            const bool closed = view_.on && !v.on;
            view_ = v;
            if (closed) { leave(); return true; }  // com o botão de voltar do telemóvel
            if (stage_ == Stage::Pay && v.on) till.seen(v.url, v.text);
        }
        if (stage_ == Stage::Pay) {
            const pro::Till::Stage before = till.stage();
            const bool sure = till.sure();
            redraw = till.tick(t) || redraw;
            if (till.stage() == pro::Till::Stage::Open && before != till.stage() && browser) { view_ = {}; browser->open(till.url(), webBox(), theme::kBack, true); }
            if (till.sure() && !sure) sureAt_ = t;
            if (till.takeFailed()) redraw = true;
            if (const std::string k = till.takeKey(); !k.empty()) {  // está paga: ativa-se logo
                shutWeb();
                till.stop();
                key_ = k;
                stage_ = Stage::Key;
                bought_ = true;
                note_.clear();
                activate();
                redraw = true;
            }
        }
        if (t - popAt_ < kPop + 40 && stage_ == Stage::Mine) redraw = true;
        const int step = static_cast<int>(t / 80);
        if ((was || spinning()) && step != step_) { step_ = step; redraw = true; }
        return redraw;
    }
    bool moving() const { return stage_ == Stage::Mine && last_ - popAt_ < kPop; }
    bool waiting() const { return browsing() || spinning(); }

    /** O botão de voltar. false = sai-se daqui. */
    bool back() {
        if (typing_) { typing_ = false; key_ = field_.value(); return true; }
        if (browsing()) { if (view_.behind && browser) browser->back(); else leave(); return true; }
        if (stage_ == Stage::Key && home() == Stage::Offer && !busy()) { stage_ = Stage::Offer; note_.clear(); return true; }
        return false;
    }

    /** true = quer-se sair daqui. [action]: 0 desce, 1 move, 2 sobe, 3 cancela. */
    bool touch(int action, int id, float x, float y) {
        if (action == 0) {
            if (ptr_ >= 0) return false;
            ptr_ = id;
            down_ = at(x, y);
            return false;
        }
        if (id != ptr_ && action != 3) return false;
        if (action == 1) return false;
        const Hit h = std::exchange(down_, Hit{});
        ptr_ = -1;
        if (action == 3 || h.a == Act::None || !(at(x, y) == h)) return false;
        return tap(h);
    }

    std::vector<Zone> zones() const {
        std::vector<Zone> z;
        const auto add = [&](const Box& b, Act a, int i = 0) { z.push_back({b, Hit{a, i}}); };
        if (browsing()) {
            add(shutBox(), Act::Shut);
            if (view_.behind) add(behindBox(), Act::Behind);
            if (view_.on) add(againBox(), Act::Again);
            if (failed()) add(retryBox(), Act::Retry);
            return z;
        }
        add(backBox(), Act::Leave);
        if (stage_ == Stage::Offer) {
            for (int i = 0; i < 2; ++i) add(planBox(i), Act::Plan, i);
            add(buyBox(), Act::Buy);
            add(haveBox(), Act::HaveKey);
        } else if (stage_ == Stage::Key) {
            if (busy()) return z;
            add(fieldBox(), Act::Key);
            if (typing_ && !field_.text.empty()) add(typing::Field::clearBox(fieldBox(), density_), Act::Clear);
            add(pasteBox(), Act::Paste);
            add(activateBox(), Act::Activate);
        } else {
            add(keyRow(), Act::Peek);
            add(doneBox(), Act::Done);
            if (browser) add(manageBox(), Act::Manage);
            add(releaseBox(), Act::Release);
        }
        return z;
    }
    Box boxOf(Act a, int i = 0) const { for (const Zone& z : zones()) if (z.hit == Hit{a, i}) return z.box; return {}; }

    void draw(Painter& g) const {
        if (browsing()) { drawWeb(g); return; }
        g.icon(kBack, backBox(), dp(20), pressed(Act::Leave) ? theme::kAccent : theme::kInk);
        if (stage_ == Stage::Offer) drawOffer(g);
        else if (stage_ == Stage::Key) drawKey(g);
        else drawMine(g);
    }
    /** O retângulo da página: tudo por baixo da nossa barra. */
    Box webBox() const { return Box{0, dp(kBar), w_, std::max(1.f, h_ - dp(kBar))}; }

private:
    static constexpr float kBar = 52.f;
    static constexpr const char* kBack = "M20 11H7.83l5.59-5.59L12 4l-8 8 8 8 1.41-1.41L7.83 13H20v-2z";
    static constexpr const char* kLock = "M18 8h-1V6c0-2.76-2.24-5-5-5S7 3.24 7 6v2H6c-1.1 0-2 .9-2 2v10c0 1.1.9 2 2 2h12c1.1 0 2-.9 2-2V10c0-1.1-.9-2-2-2zM8.9 8V6c0-1.71 1.39-3.1 3.1-3.1s3.1 1.39 3.1 3.1v2H8.9z";
    static constexpr const char* kAgain = "M17.65 6.35C16.2 4.9 14.21 4 12 4c-4.42 0-7.99 3.58-7.99 8s3.57 8 7.99 8c3.73 0 6.84-2.55 7.73-6h-2.08c-.82 2.33-3.04 4-5.65 4-3.31 0-6-2.69-6-6s2.69-6 6-6c1.66 0 3.14.69 4.22 1.78L13 11h7V4l-2.35 2.35z";
    static constexpr const char* kPrice[2] = {"19,99 USD", "2,99 USD"};

    float dp(float v) const { return v * density_; }
    Stage home() const { return pro::on() ? Stage::Mine : browser ? Stage::Offer : Stage::Key; }
    bool busy() const { return licence && licence->working() && asked_; }
    bool failed() const { return stage_ == Stage::Pay && (till.stage() == pro::Till::Stage::NoNet || till.stage() == pro::Till::Stage::Later); }
    bool spinning() const { return browsing() ? !failed() && (!view_.ready || till.sure()) : busy(); }
    void say(const std::string& s, bool bad) { note_ = s; bad_ = bad; }
    void activate() { note_.clear(); asked_ = true; if (licence && !licence->activate(key_)) told(licence->take()); }
    void shutWeb() { if (browser) browser->shut(); view_ = {}; }
    void leave() {
        const bool pay = stage_ == Stage::Pay, sure = pay && till.sure(), paid = pay && till.paid();
        shutWeb();
        till.stop();
        stage_ = home();
        if (sure && !pro::on()) { stage_ = Stage::Key; say(paid ? tr("O pagamento foi feito. A chave vai por email: cola-a aqui.") : tr("O pagamento está a ser confirmado. A chave vai por email: cola-a aqui."), false); }
        else if (pay && stage_ == Stage::Offer) note_.clear();
    }
    void buy() {
        stage_ = Stage::Pay;
        view_ = {};
        sureAt_ = 0;
        static constexpr const char* kSpoken[lang::kTongues] = {"pt-PT", "en", "es"};
        const uint32_t c = theme::kBack;
        const bool dark = (c >> 16 & 255) + (c >> 8 & 255) + (c & 255) < 384;
        till.start(std::string(plan_ ? STUDIO_PRO_MONTH : STUDIO_PRO_LIFE) + (dark ? "?theme=dark&locale=" : "?theme=light&locale=") + kSpoken[lang::now()]);
    }
    Hit at(float x, float y) const {
        const std::vector<Zone> z = zones();
        for (size_t i = z.size(); i-- > 0;) { const Box& b = z[i].box; if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return z[i].hit; }
        return {};
    }
    bool pressed(Act a, int i = 0) const { return down_ == Hit{a, i}; }
    bool tap(const Hit& h) {
        if (typing_ && h.a != Act::Key && h.a != Act::Clear) { typing_ = false; key_ = field_.value(); }
        switch (h.a) {
            case Act::Leave: return !back();
            case Act::Done: return true;
            case Act::Plan: plan_ = h.i; break;
            case Act::Buy: buy(); break;
            case Act::HaveKey: stage_ = Stage::Key; note_.clear(); break;
            case Act::Key: if (!typing_) { field_.digits = false; field_.limit = 64; field_.set(key_); typing_ = true; note_.clear(); } else ++field_.serial; break;
            case Act::Clear: field_.clear(); break;
            case Act::Paste: if (paste) paste(); break;
            case Act::Activate: if (key_.empty()) return tap(Hit{Act::Key, 0}); if (pro::keyIn(key_).empty()) say(tr("Esta chave não está completa"), true); else activate(); break;
            case Act::Peek: peek_ = !peek_; break;
            case Act::Release: if (licence && !licence->working()) { was_ = licence->licence().key; asked_ = true; licence->release(); note_.clear(); } break;
            case Act::Manage: stage_ = Stage::Desk; view_ = {}; till.stop(); browser->open(STUDIO_PRO_PORTAL, webBox(), theme::kBack, true); break;
            case Act::Shut: leave(); break;
            case Act::Behind: browser->back(); break;
            case Act::Again: browser->reload(); break;
            case Act::Retry: till.retry(); break;
            default: break;
        }
        return false;
    }

    // ---------- onde fica cada coisa ----------

    Box backBox() const { return Box{dp(10), dp(9), dp(36), dp(36)}; }
    /** O conteúdo: ao meio, com a largura que se lê bem. */
    Box body(float w, float h) const { const float bw = std::min(dp(w), w_ - dp(48)); return Box{std::round((w_ - bw) * 0.5f), std::round(std::max(dp(56), (h_ - dp(h)) * 0.5f + dp(10))), bw, dp(h)}; }
    Box offer() const { return body(740, 272); }
    Box right() const { const Box b = offer(); const float w = std::round(b.w * 0.52f); return Box{b.x + b.w - w, b.y, w, b.h}; }
    Box planBox(int i) const { const Box b = right(); return Box{b.x, b.y + dp(76) * static_cast<float>(i), b.w, dp(66)}; }
    Box buyBox() const { const Box b = right(); return Box{b.x, b.y + dp(164), b.w, dp(48)}; }
    Box haveBox() const { const Box b = right(); return Box{b.x, b.y + dp(222), b.w, dp(40)}; }
    Box sheet() const { Box b = body(460, 200); b.y = dp(66); return b; }
    Box fieldBox() const { const Box b = sheet(); return Box{b.x, b.y + dp(34), b.w, dp(46)}; }
    Box pasteBox() const { const Box b = sheet(); return Box{b.x, b.y + dp(126), std::floor(b.w * 0.34f), dp(46)}; }
    Box activateBox() const { const Box b = sheet(), p = pasteBox(); return Box{p.x + p.w + dp(10), p.y, b.x + b.w - p.x - p.w - dp(10), p.h}; }
    Box mine() const { return body(460, 268); }
    Box keyRow() const { const Box b = mine(); return Box{b.x, b.y + dp(122), b.w, dp(44)}; }
    Box doneBox() const { const Box b = mine(); return Box{b.x, b.y + dp(178), b.w, dp(46)}; }
    Box manageBox() const { const Box b = mine(); return Box{b.x, b.y + dp(230), b.w * 0.5f, dp(38)}; }
    Box releaseBox() const { const Box b = mine(); return browser ? Box{b.x + b.w * 0.5f, b.y + dp(230), b.w * 0.5f, dp(38)} : Box{b.x, b.y + dp(230), b.w, dp(38)}; }
    Box shutBox() const { return Box{dp(4), dp(4), dp(44), dp(44)}; }
    Box behindBox() const { return Box{dp(48), dp(4), dp(40), dp(44)}; }
    Box againBox() const { return Box{w_ - dp(48), dp(4), dp(44), dp(44)}; }
    Box retryBox() const { return Box{(w_ - dp(220)) * 0.5f, dp(kBar) + (h_ - dp(kBar)) * 0.5f + dp(44), dp(220), dp(46)}; }

    // ---------- desenhar ----------

    float fits(const std::string& s, float size, float room) const { return size * std::min(1.f, room / std::max(1.f, font_.width(s, size))); }
    void middle(Painter& g, const std::string& s, const Box& b, float size, uint32_t ink) const {
        size = fits(s, size, b.w);
        g.text(font_, s, b.x + (b.w - font_.width(s, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, ink);
    }
    /** O texto partido em linhas que cabem em [room]; devolve onde acaba. */
    float story(Painter& g, const std::string& s, float x, float y, float size, float room, uint32_t ink, bool centred = false) const {
        std::string line;
        const auto put = [&] { if (line.empty()) return; g.text(font_, line, centred ? x + (room - font_.width(line, size)) * 0.5f : x, y, size, ink); y += size * 1.45f; line.clear(); };
        for (size_t a = 0; a < s.size();) {
            const size_t b = std::min(s.find(' ', a), s.size());
            const std::string word = s.substr(a, b - a), next = line.empty() ? word : line + " " + word;
            if (!line.empty() && font_.width(next, size) > room) { put(); line = word; } else line = next;
            a = b + 1;
        }
        put();
        return y;
    }
    void main(Painter& g, const Box& b, const std::string& s, Act a, bool spin = false, bool strong = true) const {
        g.rrect(b, dp(theme::kKey), pressed(a) ? theme::kActive : strong ? theme::kBlue : theme::kCell);
        const uint32_t ink = strong ? theme::kWhite : theme::kStrong;
        const float size = fits(s, dp(14.5f), b.w - dp(spin ? 60 : 24)), wide = font_.width(s, size) + (spin ? dp(28) : 0.f), x = b.x + (b.w - wide) * 0.5f;
        if (spin) spinner(g, x + dp(9), b.y + b.h * 0.5f, dp(8), ink);
        g.text(font_, s, x + (spin ? dp(28) : 0.f), b.y + b.h * 0.5f + size * 0.36f, size, ink);
    }
    void link(Painter& g, const Box& b, const std::string& s, Act a) const {
        if (pressed(a)) g.rrect(b, dp(theme::kKey), theme::kPress);
        middle(g, s, Box{b.x + dp(6), b.y, b.w - dp(12), b.h}, dp(13), theme::kInk);
    }
    void spinner(Painter& g, float x, float y, float r, uint32_t ink) const {
        for (int i = 0; i < 8; ++i) {
            const float a = static_cast<float>(i) * 0.7853982f;
            const uint32_t fade = static_cast<uint32_t>(40 + 215 * ((i - static_cast<int>(last_ / 80 % 8) + 8) % 8) / 7);
            g.circle(x + std::cos(a) * r, y + std::sin(a) * r, r * 0.2f, (ink & 0xFFFFFFu) | fade << 24);
        }
    }
    void check(Painter& g, float x, float y, float r) const {
        g.circle(x, y, r, theme::kBlue);
        ui::sign(g, ui::Sign::Check, Box{x - r, y - r, 2 * r, 2 * r}, r * 1.25f, theme::kWhite);
    }
    void drawOffer(Painter& g) const {
        const Box b = offer(), r = right();
        const float room = r.x - b.x - dp(32);
        const std::string name = "Animation Studio Pro";
        const float big = fits(name, dp(28), room);
        g.text(font_, name, b.x, b.y + dp(26), big, theme::kStrong);
        float y = story(g, tr("Escolhe como queres pagar. O Pro fica logo ativo neste telemóvel."), b.x, b.y + dp(54), dp(13), room, theme::kSoft) + dp(14);
        for (const char* const s : {tr("Pagas aqui, sem sair da app"), tr("Uma chave serve para 3 telemóveis"), tr("Funciona sem internet")}) {
            check(g, b.x + dp(9), y, dp(9));
            const float size = fits(s, dp(13.5f), room - dp(30));
            g.text(font_, s, b.x + dp(30), y + size * 0.36f, size, theme::kInk);
            y += dp(31);
        }
        const char* const names[2] = {tr("Para sempre"), tr("Por mês")};
        const char* const abouts[2] = {tr("Pagas uma só vez"), tr("Renova todos os meses até cancelares")};
        for (int i = 0; i < 2; ++i) {
            const Box p = planBox(i);
            const bool on = i == plan_;
            g.rrect(p, dp(theme::kPanel), theme::kPaper);
            if (pressed(Act::Plan, i)) g.rrect(p, dp(theme::kPanel), theme::kPress);
            if (on) g.border(p, dp(theme::kPanel), dp(2), theme::kBlue);
            const float cx = p.x + dp(26), cy = p.y + p.h * 0.5f;
            if (on) { g.circle(cx, cy, dp(10), theme::kBlue); g.circle(cx, cy, dp(4), theme::kWhite); }
            else g.border(Box{cx - dp(10), cy - dp(10), dp(20), dp(20)}, dp(10), dp(1.75f), theme::kSoft);
            const float price = dp(17), wide = font_.width(kPrice[i], price), left = p.x + dp(48), space = p.w - dp(48 + 18 + 12) - wide;
            g.text(font_, names[i], left, p.y + dp(29), fits(names[i], dp(15.5f), space), theme::kStrong);
            g.text(font_, abouts[i], left, p.y + dp(48), fits(abouts[i], dp(11.5f), space), theme::kSoft);
            g.text(font_, kPrice[i], p.x + p.w - dp(18) - wide, cy + price * 0.36f, price, theme::kStrong);
        }
        main(g, buyBox(), lang::with(tr("Pagar %"), {kPrice[plan_]}), Act::Buy);
        link(g, haveBox(), tr("Já tenho uma chave"), Act::HaveKey);
        if (pro::trial()) g.text(font_, tr("Loja de testes: não se paga nada"), b.x, haveBox().y + dp(25), dp(11.5f), theme::kSoft);
    }
    void drawKey(Painter& g) const {
        const Box b = sheet(), f = fieldBox();
        const bool work = busy();
        g.text(font_, bought_ ? tr("Pagamento recebido") : tr("Ativar Pro"), dp(54), dp(33), dp(18), theme::kStrong);
        const std::string about = bought_ ? tr("Esta é a tua chave. Também a tens no email.") : tr("Escreve ou cola a chave que recebeste por email");
        g.text(font_, about, b.x, b.y + dp(16), fits(about, dp(13), b.w), theme::kSoft);
        if (typing_) field_.draw(g, font_, f, density_, "ASPRO-…");
        else {
            g.rrect(f, dp(theme::kKey), theme::kDark);
            if (bad_ && !note_.empty()) g.border(f, dp(theme::kKey), dp(1.5f), theme::kDanger);
            const std::string s = key_.empty() ? "ASPRO-…" : key_;
            const float size = fits(s, dp(14), f.w - dp(24));
            g.text(font_, s, f.x + dp(12), f.y + f.h * 0.5f + size * 0.36f, size, key_.empty() ? theme::kSoft : theme::kStrong);
        }
        const std::string note = !note_.empty() ? note_ : licence && licence->stale() && !work ? std::string(tr("Há mais de 30 dias sem confirmar: liga-te à internet")) : std::string();
        if (!note.empty()) story(g, note, b.x, f.y + f.h + dp(18), dp(12), b.w, bad_ && !note_.empty() ? theme::kDanger : theme::kInk);
        main(g, pasteBox(), tr("Colar"), Act::Paste, false, false);
        main(g, activateBox(), work ? tr("A ativar…") : tr("Ativar"), Act::Activate, work, !key_.empty() || work);
    }
    void drawMine(Painter& g) const {
        const Box b = mine();
        const float u = std::min(1.f, std::max(0.f, static_cast<float>(last_ - popAt_) / static_cast<float>(kPop))), k = 1.f + 1.7f * (u - 1.f) * (u - 1.f) * (u - 1.f) * 1.6f + 1.7f * (u - 1.f) * (u - 1.f) * 1.02f;
        check(g, b.x + b.w * 0.5f, b.y + dp(30), dp(28) * std::max(0.05f, u >= 1.f ? 1.f : k));
        middle(g, tr("Tens o Pro"), Box{b.x, b.y + dp(64), b.w, dp(30)}, dp(22), theme::kStrong);
        const std::string note = !note_.empty() ? note_ : std::string(tr("Funciona sem internet. De vez em quando confirma-se a chave."));
        middle(g, note, Box{b.x, b.y + dp(94), b.w, dp(20)}, dp(12.5f), bad_ && !note_.empty() ? theme::kDanger : theme::kSoft);
        const Box r = keyRow();
        g.rrect(r, dp(theme::kKey), pressed(Act::Peek) ? theme::kBar : theme::kPaper);
        const std::string key = licence ? licence->licence().key : std::string(), shown = peek_ ? key : "ASPRO-…" + key.substr(key.size() - std::min<size_t>(6, key.size()));
        const std::string eye = peek_ ? tr("Esconder") : tr("Ver");
        const float side = font_.width(eye, dp(12.5f)), size = fits(shown, dp(14), r.w - dp(42) - side);
        g.text(font_, shown, r.x + dp(14), r.y + r.h * 0.5f + size * 0.36f, size, theme::kInk);
        g.text(font_, eye, r.x + r.w - dp(14) - side, r.y + r.h * 0.5f + dp(4.5f), dp(12.5f), theme::kSoft);
        main(g, doneBox(), bought_ ? tr("Começar a criar") : tr("Voltar aos projetos"), Act::Done);
        if (browser) link(g, manageBox(), tr("Recibos e cancelar"), Act::Manage);
        link(g, releaseBox(), busy() ? tr("Um momento…") : tr("Retirar deste telemóvel"), Act::Release);
    }
    void drawWeb(Painter& g) const {
        const Box bar{0, 0, w_, dp(kBar)}, web = webBox();
        const bool pay = stage_ == Stage::Pay, sure = pay && till.sure(), stuck = failed();
        g.rrect(bar, 0, theme::kPaper);
        if (pressed(Act::Shut)) g.rrect(shutBox().inset(dp(4)), dp(theme::kKey), theme::kPress);
        g.icon(ui::path::kClose, shutBox(), dp(22), theme::kInk);
        if (view_.behind) g.icon(kBack, behindBox(), dp(20), pressed(Act::Behind) ? theme::kAccent : theme::kInk);
        if (view_.on) g.icon(kAgain, againBox(), dp(20), pressed(Act::Again) ? theme::kAccent : theme::kInk);
        const float x = view_.behind ? dp(92) : dp(56), room = w_ - dp(56) - x;
        const std::string title = pay && till.paid() ? tr("Pagamento recebido") : sure ? tr("A confirmar o pagamento…") : pay ? tr("Pagamento seguro") : tr("As tuas compras");
        const std::string under = sure ? (last_ - sureAt_ > kSlow ? tr("Está a demorar: a chave vai também por email") : tr("A preparar a tua chave…")) : pro::hostOf(view_.url.empty() ? till.url() : view_.url);
        const float size = fits(title, dp(15), room);
        g.text(font_, title, x, dp(under.empty() ? 31.5f : 23), size, theme::kStrong);
        if (!under.empty()) {
            const float in = sure ? 0.f : dp(14);
            if (in > 0) g.icon(kLock, Box{x - dp(1), dp(31), dp(12), dp(12)}, dp(11), theme::kSoft);
            g.text(font_, under, x + in, dp(41), fits(under, dp(11.5f), room - in), theme::kSoft);
        }
        if (!stuck && view_.load < 100) g.rect(Box{0, bar.h - dp(2), w_ * std::max(0.06f, static_cast<float>(view_.load) / 100.f), dp(2)}, theme::kBlue);
        if (view_.ready) return;  // o resto é da página
        const float mid = web.y + web.h * 0.5f;
        if (stuck) {
            const bool net = till.stage() == pro::Till::Stage::NoNet;
            middle(g, net ? tr("Sem internet") : tr("A loja não respondeu"), Box{dp(24), mid - dp(44), w_ - dp(48), dp(30)}, dp(20), theme::kStrong);
            middle(g, net ? tr("Liga-te à internet e tenta outra vez") : tr("Tenta outra vez daqui a pouco"), Box{dp(24), mid - dp(10), w_ - dp(48), dp(24)}, dp(13), theme::kSoft);
            main(g, retryBox(), tr("Tentar outra vez"), Act::Retry);
            return;
        }
        spinner(g, w_ * 0.5f, mid - dp(56), dp(15), theme::kInk);
        middle(g, pay ? tr("A abrir o pagamento…") : tr("A abrir as tuas compras…"), Box{dp(24), mid - dp(20), w_ - dp(48), dp(28)}, dp(16), theme::kStrong);
        if (pay) middle(g, std::string(plan_ ? tr("Por mês") : tr("Para sempre")) + ": " + kPrice[plan_], Box{dp(24), mid + dp(8), w_ - dp(48), dp(22)}, dp(13), theme::kSoft);
    }

    const float& density_;
    const font::Font& font_;
    float w_ = 0, h_ = 0;
    Stage stage_ = Stage::Offer;
    int plan_ = 0, step_ = 0, ptr_ = -1;
    std::string key_, was_, note_;
    bool bad_ = false, typing_ = false, peek_ = false, bought_ = false, asked_ = false;
    typing::Field field_;
    Browser::View view_;
    Hit down_;
    int64_t last_ = 0, popAt_ = -100000, sureAt_ = 0;
};

}  // namespace studio::counter
