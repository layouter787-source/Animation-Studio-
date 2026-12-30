// O balcão do Pro: entrar na conta (código por email ou Google), escolher o plano, pagar sem sair da app, e o que se vê depois de ter o Pro.
// O Pro é da conta: não há chaves para escrever, nem nada sobre onde está instalado. A página do pagamento é a única coisa que não se desenha
// aqui: o navegador (Browser) ocupa o retângulo que lhe damos, por baixo da nossa barra. O Google abre-se fora da app (o Google não deixa entrar
// num navegador embutido) e volta por animationstudio://entrar.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "studio_account.hpp"
#include "studio_lang.hpp"
#include "studio_painter.hpp"
#include "studio_pro.hpp"
#include "studio_showcase.hpp"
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

enum class Act : int { None, Leave, Plan, Buy, Login, Email, Clear, Send, Google, Code, Paste, Enter, Again, Other, SignOut, Erase, Manage, Done, Show,
                       Shut, Behind, Reload, Retry };
struct Hit { Act a = Act::None; int i = 0; bool operator==(const Hit& o) const { return a == o.a && i == o.i; } };
struct Zone { Box box; Hit hit; };

class Counter {
public:
    enum class Stage : int { Offer, Login, Code, Pay, Mine, Desk };
    static constexpr int64_t kPop = 420, kBurst = 900, kEnter = 460, kSlow = 25000, kFrame = 33, kSure = 4000;

    pro::Account* account = nullptr;
    pro::Till till;
    Browser* browser = nullptr;                          // nulo: nesta versão não se compra nada
    std::function<void()> paste;                         // pede o que está copiado; chega por pasted()
    std::function<void(const std::string&)> outside;    // abre uma página no navegador do telemóvel (para o Google); nulo: sem Google

    Counter(const float& density, const font::Font& f) : density_(density), font_(f) {}

    void layout(int w, int h) { w_ = static_cast<float>(w); h_ = static_cast<float>(h); if (browsing() && browser) browser->place(webBox()); }
    /** [f]: a ferramenta que se quis usar, que é a primeira a mostrar-se. */
    void open(int f = 0) {
        stage_ = home();
        note_.clear(); bad_ = typing_ = bought_ = buying_ = false;
        ptr_ = -1; down_ = {}; eraseAt_ = -100000;
        enter();
        show_.open(last_, f);
        till.account = account;
        if (account) account->look();  // o plano e o email voltam do servidor sem a pessoa fazer nada
    }
    Stage stage() const { return stage_; }
    /** A ferramenta que está no palco. */
    int showing() const { return show_.shown(); }
    const std::string& note() const { return note_; }
    int plan() const { return plan_; }
    const std::string& email() const { return email_; }
    bool browsing() const { return stage_ == Stage::Pay || stage_ == Stage::Desk; }
    typing::Field* typing() { return typing_ ? &field_ : nullptr; }
    void endTyping() {
        if (!typing_) return;
        typing_ = false;
        if (stage_ == Stage::Login) { email_ = field_.value(); if (!email_.empty()) sendCode(); }
        else if (stage_ == Stage::Code) { code_ = digits(field_.value()); if (code_.size() >= 6) enterCode(); }
    }
    /** O que se colou: no código, só os algarismos. */
    void pasted(const std::string& text) {
        if (stage_ != Stage::Code) return;
        const std::string d = digits(text);
        if (d.size() < 6 || d.size() > 10) { say(tr("Não há nenhum código copiado"), true); return; }
        typing_ = false;
        code_ = d;
        enterCode();
    }
    /** O que se passou com a conta. */
    void told(pro::News n) {
        till.told(n);
        if (n == pro::News::None) return;
        switch (n) {
            case pro::News::On:
                note_.clear(); code_.clear();
                if (!browsing()) { stage_ = Stage::Mine; popAt_ = last_; enter(); }
                return;
            case pro::News::In:  // entrou, ainda sem o Pro: se ia comprar, segue para o pagamento
                note_.clear(); code_.clear();
                if (stage_ == Stage::Login || stage_ == Stage::Code) { if (buying_ && browser) { buy(); return; } stage_ = Stage::Offer; enter(); }
                return;
            case pro::News::Sent:
                if (stage_ == Stage::Login || stage_ == Stage::Code) { stage_ = Stage::Code; code_.clear(); enter(); say(lang::with(tr("Enviámos um código para %"), {account ? account->asked() : email_}), false); }
                return;
            case pro::News::Out: case pro::News::Gone: case pro::News::Ended:
                if (!browsing()) { stage_ = home(); enter(); }
                say(words(n), n == pro::News::Ended);
                return;
            case pro::News::Off:
                if (stage_ == Stage::Mine) { stage_ = home(); enter(); }
                say(words(n), true);
                return;
            default:
                if (browsing() && n != pro::News::Nothing) return;  // o pagamento mostra o seu próprio aviso
                say(words(n), true);
                return;
        }
    }
    static const char* words(pro::News n) {
        switch (n) {
            case pro::News::On: return tr("O Pro está ativo na tua conta");
            case pro::News::Off: return tr("O Pro desta conta acabou");
            case pro::News::In: return tr("Entraste na tua conta");
            case pro::News::Wrong: return tr("Este código não está certo ou já passou do prazo");
            case pro::News::BadEmail: return tr("Este email não está completo");
            case pro::News::NoNet: return tr("Sem internet: liga-te e tenta outra vez");
            case pro::News::Later: return tr("O servidor não respondeu: tenta daqui a pouco");
            case pro::News::Slow: return tr("Muitas tentativas seguidas: espera um bocadinho");
            case pro::News::Shared: return tr("Esta conta já entrou muitas vezes este mês: tenta daqui a uns dias");
            case pro::News::Out: return tr("Saíste da conta");
            case pro::News::Ended: return tr("A sessão acabou: entra outra vez");
            case pro::News::Gone: return tr("A conta foi apagada");
            case pro::News::Google: return tr("Não foi possível entrar com o Google");
            case pro::News::Nothing: return tr("Ainda não há compras nesta conta");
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
        }
        if (stage_ == Stage::Pay) {
            const pro::Till::Stage before = till.stage();
            const bool sure = till.sure();
            redraw = till.tick(t) || redraw;
            if (till.stage() == pro::Till::Stage::Open && before != till.stage() && browser && !till.url().empty()) { view_ = {}; browser->open(till.url(), webBox(), theme::kBack, true); }
            if (till.sure() && !sure) sureAt_ = t;
            if (till.takeFailed()) redraw = true;
            if (pro::on()) {  // está pago e a conta já trouxe o Pro
                shutWeb();
                till.stop();
                bought_ = true;
                note_.clear();
                stage_ = Stage::Mine;
                popAt_ = t;
                enter();
                redraw = true;
            }
        }
        if (account && stage_ != Stage::Desk) if (const std::string link = account->takeLink(); !link.empty() && browser && !browsing()) {
            stage_ = Stage::Desk; view_ = {}; till.stop(); browser->open(link, webBox(), theme::kBack, true); redraw = true;
        }
        if (stage_ != Stage::Login && stage_ != Stage::Code && !(browsing() && (view_.ready || failed()))) show_.tick(t);
        if (alive() && t - drawnAt_ >= kFrame) redraw = true;
        if (redraw) drawnAt_ = t;
        const int step = static_cast<int>(t / 80);
        if ((was || spinning()) && step != step_) { step_ = step; redraw = true; }
        if (eraseAt_ > 0 && t - eraseAt_ > kSure && t - eraseAt_ < kSure + 100) redraw = true;
        return redraw;
    }
    /** Há movimento no ecrã: trinta imagens por segundo chegam. */
    bool alive() const { return stage_ == Stage::Offer || stage_ == Stage::Mine || (stage_ == Stage::Pay && !view_.ready && !failed()) || last_ - shakeAt_ < 360 || last_ - enterAt_ < kEnter; }
    bool waiting() const { return browsing() || spinning() || (eraseAt_ > 0 && last_ - eraseAt_ < kSure + 100); }

    /** O botão de voltar. false = sai-se daqui. */
    bool back() {
        if (typing_) { typing_ = false; keep(); return true; }
        if (browsing()) { if (view_.behind && browser) browser->back(); else leave(); return true; }
        if (stage_ == Stage::Code && !busy()) { stage_ = Stage::Login; note_.clear(); enter(); return true; }
        if (stage_ == Stage::Login && !busy() && home() == Stage::Offer) { stage_ = Stage::Offer; buying_ = false; note_.clear(); enter(); return true; }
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
            if (view_.on) add(againBox(), Act::Reload);
            if (failed()) add(retryBox(), Act::Retry);
            return z;
        }
        add(backBox(), Act::Leave);
        if (stage_ == Stage::Offer) {
            for (int i = 0; i < showcase::kFeatures; ++i) add(showcase::Showcase::cell(stripBox(), i, density_), Act::Show, i);
            if (browser) { for (int i = 0; i < 2; ++i) add(planBox(i), Act::Plan, i); add(buyBox(), Act::Buy); }
            else if (!signedIn()) add(buyBox(), Act::Login);
            if (signedIn()) { add(outBox(), Act::SignOut); add(eraseBox(), Act::Erase); }
            else if (browser) add(haveBox(), Act::Login);
        } else if (stage_ == Stage::Login) {
            if (busy()) return z;
            add(fieldBox(), Act::Email);
            if (typing_ && !field_.text.empty()) add(typing::Field::clearBox(fieldBox(), density_), Act::Clear);
            add(sendBox(), Act::Send);
            if (outside) add(googleBox(), Act::Google);
        } else if (stage_ == Stage::Code) {
            if (busy()) return z;
            add(fieldBox(), Act::Code);
            if (typing_ && !field_.text.empty()) add(typing::Field::clearBox(fieldBox(), density_), Act::Clear);
            add(pasteBox(), Act::Paste);
            add(enterBox(), Act::Enter);
            add(againLink(), Act::Again);
            add(otherLink(), Act::Other);
        } else {
            for (int i = 0; i < showcase::kFeatures; ++i) add(showcase::Showcase::cell(stripBox(), i, density_), Act::Show, i);
            add(doneBox(), Act::Done);
            if (browser) add(manageBox(), Act::Manage);
            add(outMine(), Act::SignOut);
            add(eraseMine(), Act::Erase);
        }
        return z;
    }
    Box boxOf(Act a, int i = 0) const { for (const Zone& z : zones()) if (z.hit == Hit{a, i}) return z.box; return {}; }

    void draw(Painter& g) const {
        if (browsing()) { drawWeb(g); return; }
        g.icon(kBack, backBox(), dp(20), pressed(Act::Leave) ? theme::kAccent : theme::kInk);
        if (stage_ == Stage::Offer) drawOffer(g);
        else if (stage_ == Stage::Login) drawLogin(g);
        else if (stage_ == Stage::Code) drawCode(g);
        else drawMine(g);
    }
    /** O retângulo da página: tudo por baixo da nossa barra. */
    Box webBox() const { return Box{0, dp(kBar), w_, std::max(1.f, h_ - dp(kBar))}; }

private:
    static constexpr float kBar = 52.f;
    static constexpr const char* kBack = "M20 11H7.83l5.59-5.59L12 4l-8 8 8 8 1.41-1.41L7.83 13H20v-2z";
    static constexpr const char* kLock = "M18 8h-1V6c0-2.76-2.24-5-5-5S7 3.24 7 6v2H6c-1.1 0-2 .9-2 2v10c0 1.1.9 2 2 2h12c1.1 0 2-.9 2-2V10c0-1.1-.9-2-2-2zM8.9 8V6c0-1.71 1.39-3.1 3.1-3.1s3.1 1.39 3.1 3.1v2H8.9z";
    static constexpr const char* kAgain = "M17.65 6.35C16.2 4.9 14.21 4 12 4c-4.42 0-7.99 3.58-7.99 8s3.57 8 7.99 8c3.73 0 6.84-2.55 7.73-6h-2.08c-.82 2.33-3.04 4-5.65 4-3.31 0-6-2.69-6-6s2.69-6 6-6c1.66 0 3.14.69 4.22 1.78L13 11h7V4l-2.35 2.35z";
    static constexpr const char* kMail = "M20 4H4c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h16c1.1 0 2-.9 2-2V6c0-1.1-.9-2-2-2zm0 4l-8 5-8-5V6l8 5 8-5v2z";
    static constexpr const char* kPrice[2] = {"19,99 USD", "2,99 USD"};
    static constexpr const char* kSum[2] = {"19,99", "2,99"};

    float dp(float v) const { return v * density_; }
    bool signedIn() const { return account && account->signedIn(); }
    Stage home() const { return pro::on() ? Stage::Mine : (browser || signedIn()) ? Stage::Offer : Stage::Login; }
    bool busy() const { return account && account->working() && asked_; }
    bool failed() const { return stage_ == Stage::Pay && (till.stage() == pro::Till::Stage::NoNet || till.stage() == pro::Till::Stage::Later); }
    bool spinning() const { return browsing() ? !failed() && (!view_.ready || till.sure()) : busy(); }
    void say(const std::string& s, bool bad) { note_ = s; bad_ = bad; if (bad) shakeAt_ = last_; }
    void enter() { enterAt_ = last_; }
    void shutWeb() { if (browser) browser->shut(); view_ = {}; }
    static std::string digits(const std::string& s) { std::string d; for (const char c : s) if (c >= '0' && c <= '9') d += c; return d; }
    /** O que estava a ser escrito fica, ao sair do campo. */
    void keep() { if (stage_ == Stage::Login) email_ = field_.value(); else if (stage_ == Stage::Code) code_ = digits(field_.value()); }
    void sendCode() {
        note_.clear();
        if (pro::cleanEmail(email_).empty()) { say(words(pro::News::BadEmail), true); return; }
        asked_ = true;
        if (account && !account->askCode(email_)) told(account->take());
    }
    void enterCode() {
        note_.clear();
        asked_ = true;
        if (account && !account->enter(code_)) told(account->take());
    }
    void leave() {
        const bool pay = stage_ == Stage::Pay, sure = pay && till.sure();
        shutWeb();
        till.stop();
        buying_ = false;
        stage_ = home();
        enter();
        if (sure && !pro::on()) say(tr("O pagamento está a ser confirmado: o Pro chega à tua conta daqui a pouco"), false);
        else if (pay) note_.clear();
    }
    void buy() {
        buying_ = true;
        if (!signedIn()) { stage_ = Stage::Login; note_ = tr("Entra para o Pro ficar na tua conta"); bad_ = false; enter(); return; }
        stage_ = Stage::Pay;
        view_ = {};
        sureAt_ = 0;
        static constexpr const char* kSpoken[lang::kTongues] = {"pt-PT", "en", "es"};
        const uint32_t c = theme::kBack;
        const bool dark = (c >> 16 & 255) + (c >> 8 & 255) + (c & 255) < 384;
        till.account = account;
        till.start(plan_ ? "mensal" : "vitalicio", kSpoken[lang::now()], dark);
    }
    Hit at(float x, float y) const {
        const std::vector<Zone> z = zones();
        for (size_t i = z.size(); i-- > 0;) { const Box& b = z[i].box; if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return z[i].hit; }
        return {};
    }
    bool pressed(Act a, int i = 0) const { return down_ == Hit{a, i}; }
    void type(bool numbers, const std::string& now) {
        if (!typing_) { field_.digits = numbers; field_.limit = numbers ? 10 : 120; field_.set(now); typing_ = true; note_.clear(); } else ++field_.serial;
    }
    bool tap(const Hit& h) {
        if (typing_ && h.a != Act::Email && h.a != Act::Code && h.a != Act::Clear) { typing_ = false; keep(); }
        if (h.a != Act::Erase) eraseAt_ = -100000;
        switch (h.a) {
            case Act::Leave: return !back();
            case Act::Done: return true;
            case Act::Plan: if (plan_ != h.i) { plan_ = h.i; planAt_ = last_; } break;
            case Act::Show: show_.pick(h.i); break;
            case Act::Buy: buy(); break;
            case Act::Login: buying_ = false; stage_ = Stage::Login; note_.clear(); enter(); break;
            case Act::Email: type(false, email_); break;
            case Act::Code: type(true, code_); break;
            case Act::Clear: field_.clear(); break;
            case Act::Send: if (email_.empty()) return tap(Hit{Act::Email, 0}); sendCode(); break;
            case Act::Google:
                if (account && outside) { const std::string link = account->google(); if (!link.empty()) { note_.clear(); outside(link); } }
                break;
            case Act::Paste: if (paste) paste(); break;
            case Act::Enter: if (code_.empty()) return tap(Hit{Act::Code, 0}); if (code_.size() < 6) say(words(pro::News::Wrong), true); else enterCode(); break;
            case Act::Again: sendCode(); break;
            case Act::Other: stage_ = Stage::Login; code_.clear(); note_.clear(); enter(); break;
            case Act::SignOut: if (account) { account->signOut(); told(account->take()); } break;
            case Act::Erase:  // duas vezes, para não se apagar sem querer
                if (last_ - eraseAt_ > kSure) { eraseAt_ = last_; break; }
                eraseAt_ = -100000;
                asked_ = true;
                if (account) account->erase();
                break;
            case Act::Manage: if (account && !account->working()) { asked_ = true; account->receipts(); } break;
            case Act::Shut: leave(); break;
            case Act::Behind: browser->back(); break;
            case Act::Reload: browser->reload(); break;
            case Act::Retry: till.retry(); break;
            default: break;
        }
        return false;
    }

    // ---------- onde fica cada coisa ----------

    Box backBox() const { return Box{dp(10), dp(9), dp(36), dp(36)}; }
    /** O conteúdo: ao meio, com a largura que se lê bem. */
    Box body(float w, float h) const { const float bw = std::min(dp(w), w_ - dp(48)); return Box{std::round((w_ - bw) * 0.5f), std::round(std::max(dp(56), (h_ - dp(h)) * 0.5f + dp(10))), bw, dp(h)}; }
    Box offer() const { return body(808, 282); }
    Box right() const { const Box b = offer(); const float w = std::round(b.w * 0.41f); return Box{b.x + b.w - w, b.y, w, b.h}; }
    Box stageBox() const { const Box b = offer(); return Box{b.x, b.y, right().x - b.x - dp(26), b.h - dp(70)}; }
    Box stripBox() const { const Box b = stageBox(); return Box{b.x, b.y + b.h + dp(15), b.w, dp(55)}; }
    Box planBox(int i) const { const Box b = right(); return Box{b.x, b.y + dp(78) * static_cast<float>(i), b.w, dp(68)}; }
    Box buyBox() const { const Box b = right(); return browser ? Box{b.x, b.y + dp(164), b.w, dp(52)} : Box{b.x, b.y + dp(150), b.w, dp(52)}; }
    Box haveBox() const { const Box b = right(); return Box{b.x, b.y + dp(246), b.w, dp(36)}; }
    /** Quem já entrou: o email, e Sair / Apagar a conta, por baixo do botão. */
    Box whoRow() const { const Box b = right(); return Box{b.x, b.y + dp(browser ? 236 : 222), b.w, dp(18)}; }
    Box outBox() const { const Box r = whoRow(); return Box{r.x, r.y + dp(22), r.w * 0.4f, dp(34)}; }
    Box eraseBox() const { const Box r = whoRow(); return Box{r.x + r.w * 0.4f, r.y + dp(22), r.w * 0.6f, dp(34)}; }
    Box sheet() const { Box b = body(460, 200); b.y = dp(66); return b; }
    Box fieldBox() const { const Box b = sheet(); return Box{b.x, b.y + dp(34), b.w, dp(46)}; }
    Box sendBox() const { const Box f = fieldBox(); return Box{f.x, f.y + f.h + dp(12), f.w, dp(46)}; }
    Box googleBox() const { const Box s = sendBox(); return Box{s.x, s.y + s.h + dp(34), s.w, dp(46)}; }
    Box pasteBox() const { const Box b = sheet(); return Box{b.x, b.y + dp(96), std::floor(b.w * 0.34f), dp(46)}; }
    Box enterBox() const { const Box b = sheet(), p = pasteBox(); return Box{p.x + p.w + dp(10), p.y, b.x + b.w - p.x - p.w - dp(10), p.h}; }
    Box againLink() const { const Box p = pasteBox(), b = sheet(); return Box{b.x, p.y + p.h + dp(10), b.w * 0.5f, dp(36)}; }
    Box otherLink() const { const Box a = againLink(), b = sheet(); return Box{b.x + b.w * 0.5f, a.y, b.w * 0.5f, a.h}; }
    Box mine() const { return right(); }
    Box doneBox() const { const Box b = mine(); return Box{b.x, b.y + dp(158), b.w, dp(50)}; }
    Box manageBox() const { const Box b = mine(); return Box{b.x, b.y + dp(214), b.w * 0.5f, dp(36)}; }
    Box outMine() const { const Box b = mine(); return browser ? Box{b.x + b.w * 0.5f, b.y + dp(214), b.w * 0.5f, dp(36)} : Box{b.x, b.y + dp(214), b.w, dp(36)}; }
    Box eraseMine() const { const Box b = mine(); return Box{b.x, b.y + dp(252), b.w, dp(30)}; }
    Box shutBox() const { return Box{dp(4), dp(4), dp(44), dp(44)}; }
    Box behindBox() const { return Box{dp(48), dp(4), dp(40), dp(44)}; }
    Box againBox() const { return Box{w_ - dp(48), dp(4), dp(44), dp(44)}; }
    Box retryBox() const { return Box{(w_ - dp(220)) * 0.5f, dp(kBar) + (h_ - dp(kBar)) * 0.5f + dp(44), dp(220), dp(46)}; }

    // ---------- desenhar ----------

    /** Cada peça entra pouco depois da anterior; [far] é de onde vem. */
    float slide(int order, float far) const { const float u = std::min(1.f, std::max(0.f, (static_cast<float>(last_ - enterAt_) - 45.f * static_cast<float>(order)) / static_cast<float>(kEnter - 180))); return far * (1.f - u) * (1.f - u) * (1.f - u); }
    static Box moved(Box b, float dx, float dy = 0) { b.x += dx; b.y += dy; return b; }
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
    void main(Painter& g, Box b, const std::string& s, Act a, bool spin = false, bool strong = true) const {
        if (pressed(a)) b = b.inset(dp(1.5f));
        g.rrect(b, dp(theme::kKey), pressed(a) ? theme::kActive : strong ? theme::kBlue : theme::kCell);
        if (strong && !spin && stage_ != Stage::Login && stage_ != Stage::Code) {  // um brilho que passa de vez em quando
            const float u = static_cast<float>(last_ % 3600) / 700.f, x = b.x - dp(40) + (b.w + dp(60)) * u;
            if (u < 1.f) { g.clip(Box{b.x + dp(3), b.y, b.w - dp(6), b.h}); g.fresh({4, x, b.y + b.h, x + dp(16), b.y, x + dp(40), b.y, x + dp(24), b.y + b.h}, 0x30FFFFFFu); g.unclip(); }
        }
        const uint32_t ink = strong ? theme::kWhite : theme::kStrong;
        const float size = fits(s, dp(b.h > dp(48) ? 16.f : 14.5f), b.w - dp(spin ? 60 : 24)), wide = font_.width(s, size) + (spin ? dp(28) : 0.f), x = b.x + (b.w - wide) * 0.5f;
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
    void drawShow(Painter& g) const {
        const float dy = slide(0, dp(26));
        show_.stage(g, font_, moved(stageBox(), 0, dy), density_);
        show_.strip(g, font_, moved(stripBox(), 0, slide(1, dp(40))), density_);
    }
    /** Uma linha pequena de texto num botão sem fundo; [danger] a vermelho. */
    void quiet(Painter& g, const Box& b, const std::string& s, Act a, bool danger = false) const {
        if (pressed(a)) g.rrect(b, dp(theme::kKey), theme::kPress);
        middle(g, s, Box{b.x + dp(4), b.y, b.w - dp(8), b.h}, dp(12.5f), danger ? theme::kDanger : theme::kInk);
    }
    std::string eraseWord() const { return last_ - eraseAt_ <= kSure ? tr("Toca outra vez para apagar") : tr("Apagar a conta"); }
    void drawOffer(Painter& g) const {
        g.text(font_, "Animation Studio Pro", dp(54), dp(34), dp(20), theme::kStrong);
        drawShow(g);
        if (browser) {
            const char* const names[2] = {tr("Para sempre"), tr("Por mês")};
            const char* const abouts[2] = {tr("Um só pagamento"), tr("Cancelas quando quiseres")};
            const float u = std::min(1.f, static_cast<float>(last_ - planAt_) / 200.f), go = 1.f - (1.f - u) * (1.f - u);
            for (int i = 0; i < 2; ++i) {
                const Box p = moved(planBox(i), slide(1 + i, dp(60)));
                g.rrect(p, dp(14), pressed(Act::Plan, i) ? theme::kBar : theme::kPaper);
            }
            const Box a = planBox(1 - plan_), z = planBox(plan_);  // a moldura escorrega de um plano para o outro
            g.border(moved(Box{z.x, a.y + (z.y - a.y) * go, z.w, z.h}, slide(1 + plan_, dp(60))), dp(14), dp(2.5f), theme::kBlue);
            for (int i = 0; i < 2; ++i) {
                const Box p = moved(planBox(i), slide(1 + i, dp(60)));
                const bool on = i == plan_;
                const float cx = p.x + dp(26), cy = p.y + p.h * 0.5f;
                if (on) check(g, cx, cy, dp(11) * (0.6f + 0.4f * go));
                else g.border(Box{cx - dp(11), cy - dp(11), dp(22), dp(22)}, dp(11), dp(1.75f), theme::kSoft);
                const std::string unit = i ? std::string(tr("USD por mês")) : std::string("USD");
                const float sum = dp(24), wide = std::max(font_.width(kSum[i], sum), font_.width(unit, dp(10.5f))), left = p.x + dp(50), space = p.w - dp(50 + 16 + 10) - wide, end = p.x + p.w - dp(16);
                g.text(font_, names[i], left, p.y + dp(30), fits(names[i], dp(16), space), theme::kStrong);
                g.text(font_, abouts[i], left, p.y + dp(49), fits(abouts[i], dp(12), space), theme::kSoft);
                g.text(font_, kSum[i], end - font_.width(kSum[i], sum), p.y + dp(35), sum, theme::kStrong);
                g.text(font_, unit, end - font_.width(unit, dp(10.5f)), p.y + dp(51), dp(10.5f), theme::kSoft);
            }
            main(g, moved(buyBox(), slide(3, dp(60))), tr("Continuar"), Act::Buy);
            if (!signedIn()) {
                const std::string safe = pro::trial() ? tr("Loja de testes da Polar") : tr("Pagamento seguro com a Polar");
                const Box b = moved(buyBox(), slide(4, dp(60)));
                const float size = fits(safe, dp(12), b.w - dp(30)), x = b.x + (b.w - font_.width(safe, size) - dp(18)) * 0.5f, y = b.y + b.h + dp(20);
                g.icon(kLock, Box{x, y - dp(11.5f), dp(14), dp(14)}, dp(14), theme::kSoft);
                g.text(font_, safe, x + dp(18), y, size, theme::kSoft);
                link(g, moved(haveBox(), slide(5, dp(60))), tr("Já tenho conta: entrar"), Act::Login);
            }
        } else {
            const Box r = right();
            story(g, tr("O Pro fica na tua conta. Entra para o abrir aqui."), r.x, r.y + dp(40), dp(15), r.w, theme::kStrong);
            if (!signedIn()) main(g, moved(buyBox(), slide(3, dp(60))), tr("Entrar"), Act::Login);
        }
        if (signedIn()) {
            const Box w = whoRow();
            const std::string who = lang::with(tr("Entraste como %"), {account->email()});
            middle(g, who, w, dp(12), theme::kSoft);
            quiet(g, outBox(), busy() ? tr("Um momento…") : tr("Sair"), Act::SignOut);
            quiet(g, eraseBox(), eraseWord(), Act::Erase, true);
        }
        if (!note_.empty()) middle(g, note_, Box{right().x, offer().y + offer().h + dp(4), right().w, dp(20)}, dp(12), bad_ ? theme::kDanger : theme::kInk);
    }
    float nudge() const { const float since = static_cast<float>(last_ - shakeAt_); return since < 360 ? std::sin(since * 0.055f) * dp(7) * (1.f - since / 360.f) : 0.f; }
    void field(Painter& g, const Box& f, const std::string& value, const char* hint) const {
        if (typing_) { field_.draw(g, font_, f, density_, hint); return; }
        g.rrect(f, dp(theme::kKey), theme::kDark);
        if (bad_ && !note_.empty()) g.border(f, dp(theme::kKey), dp(1.5f), theme::kDanger);
        const std::string s = value.empty() ? hint : value;
        const float size = fits(s, dp(15), f.w - dp(24));
        g.text(font_, s, f.x + dp(12), f.y + f.h * 0.5f + size * 0.36f, size, value.empty() ? theme::kSoft : theme::kStrong);
    }
    void drawLogin(Painter& g) const {
        const Box b = sheet(), f = moved(fieldBox(), nudge());
        const bool work = busy();
        g.text(font_, tr("Entrar"), dp(54), dp(33), dp(18), theme::kStrong);
        const std::string about = tr("O Pro fica na tua conta. Não precisas de palavra-passe.");
        g.text(font_, about, b.x, b.y + dp(16), fits(about, dp(13), b.w), theme::kSoft);
        field(g, f, email_, tr("o teu email"));
        main(g, sendBox(), work ? tr("A enviar…") : tr("Receber código"), Act::Send, work, true);
        float y = sendBox().y + sendBox().h + dp(17);
        if (outside) {
            const Box o = googleBox();
            const std::string orw = tr("ou");
            const float ow = font_.width(orw, dp(12));
            g.rect(Box{b.x, y - dp(4), (b.w - ow) * 0.5f - dp(10), dp(1)}, theme::kCell);
            g.rect(Box{b.x + (b.w + ow) * 0.5f + dp(10), y - dp(4), (b.w - ow) * 0.5f - dp(10), dp(1)}, theme::kCell);
            g.text(font_, orw, b.x + (b.w - ow) * 0.5f, y, dp(12), theme::kSoft);
            Box k = o;
            if (pressed(Act::Google)) k = k.inset(dp(1.5f));
            g.rrect(k, dp(theme::kKey), pressed(Act::Google) ? theme::kActive : theme::kCell);
            const std::string s = tr("Continuar com o Google");
            const float size = fits(s, dp(15), k.w - dp(70)), wide = font_.width(s, size) + dp(30), x = k.x + (k.w - wide) * 0.5f, cy = k.y + k.h * 0.5f;
            gee(g, x + dp(10), cy, dp(10));
            g.text(font_, s, x + dp(30), cy + size * 0.36f, size, theme::kStrong);
            y = o.y + o.h + dp(18);
        }
        if (!note_.empty()) story(g, note_, b.x, y, dp(12), b.w, bad_ ? theme::kDanger : theme::kSoft);
    }
    /** A marca do Google, desenhada aqui: um G com as quatro cores dele. */
    void gee(Painter& g, float x, float y, float r) const {
        static constexpr uint32_t c[4] = {0xFF4285F4u, 0xFF34A853u, 0xFFFBBC05u, 0xFFEA4335u};  // azul, verde, amarelo, vermelho
        static constexpr float from[4] = {-0.25f, 0.95f, 2.15f, 2.95f}, to[4] = {0.75f, 2.15f, 2.95f, 5.25f};
        const float w = r * 0.42f;
        for (int k = 0; k < 4; ++k)
            for (float a = from[k]; a < to[k]; a += 0.12f) {
                const float b = std::min(to[k], a + 0.14f), rr = r - w * 0.5f;
                g.capsule(x + std::cos(a) * rr, y + std::sin(a) * rr, x + std::cos(b) * rr, y + std::sin(b) * rr, w * 0.5f, c[k]);
            }
        g.capsule(x + r * 0.02f, y, x + r - w * 0.4f, y, w * 0.5f, c[0]);
    }
    void drawCode(Painter& g) const {
        const Box b = sheet(), f = moved(fieldBox(), nudge());
        const bool work = busy();
        g.text(font_, tr("Escreve o código"), dp(54), dp(33), dp(18), theme::kStrong);
        const std::string to = account ? account->asked() : email_;
        g.icon(kMail, Box{b.x, b.y + dp(3), dp(16), dp(16)}, dp(16), theme::kSoft);
        const std::string about = lang::with(tr("Enviámos um código para %"), {to});
        g.text(font_, about, b.x + dp(22), b.y + dp(16), fits(about, dp(13), b.w - dp(22)), theme::kSoft);
        field(g, f, code_, "00000000");
        main(g, pasteBox(), tr("Colar"), Act::Paste, false, false);
        main(g, enterBox(), work ? tr("A entrar…") : tr("Entrar"), Act::Enter, work, !code_.empty() || work);
        link(g, againLink(), tr("Enviar outro código"), Act::Again);
        link(g, otherLink(), tr("Mudar de email"), Act::Other);
        const std::string note = note_.empty() || note_ == about ? std::string(tr("Vê também a pasta de spam")) : note_;
        story(g, note, b.x, againLink().y + againLink().h + dp(16), dp(12), b.w, bad_ && !note_.empty() ? theme::kDanger : theme::kSoft);
    }
    void drawMine(Painter& g) const {
        g.text(font_, "Animation Studio Pro", dp(54), dp(34), dp(20), theme::kStrong);
        drawShow(g);
        const Box b = mine();
        const float cx = b.x + b.w * 0.5f, cy = b.y + dp(30), since = static_cast<float>(last_ - popAt_);
        if (since < static_cast<float>(kBurst)) {  // riscos de cor que saltam do visto
            static constexpr uint32_t c[5] = {0xFFFF8A4Cu, 0xFFFFCB57u, 0xFF3FD6A2u, 0xFFF2709Cu, 0xFF58B7F6u};
            const float u = since / static_cast<float>(kBurst), out = 1.f - (1.f - u) * (1.f - u) * (1.f - u);
            for (int i = 0; i < 20; ++i) {
                const float a = static_cast<float>(i) * 0.3141593f + 0.1f, far = dp(i % 2 ? 74 : 54), r0 = dp(26) + far * out, r1 = r0 + dp(13) * (1.f - u);
                g.capsule(cx + std::cos(a) * r0, cy + std::sin(a) * r0, cx + std::cos(a) * r1, cy + std::sin(a) * r1, dp(5) * (1.f - u), c[i % 5]);
            }
        }
        const float u = std::min(1.f, std::max(0.f, since / static_cast<float>(kPop))), v = u - 1.f;
        check(g, cx, cy, dp(27) * std::max(0.05f, 1.f + 2.7f * v * v * v + 1.7f * v * v));
        middle(g, tr("Tens o Pro"), Box{b.x, b.y + dp(62), b.w, dp(30)}, dp(22), theme::kStrong);
        std::string plan = account && account->kind() == "vitalicio" ? tr("Para sempre") : tr("Por mês");
        if (account && account->ends() > 0) {
            char d[40];
            const std::time_t e = static_cast<std::time_t>(account->ends());
            std::tm t{};
            gmtime_r(&e, &t);
            std::snprintf(d, sizeof d, "%02d/%02d/%04d", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
            plan = lang::with(tr("Por mês, até %"), {d});
        }
        const std::string note = !note_.empty() ? note_ : plan + (account && !account->email().empty() ? "  ·  " + account->email() : std::string());
        middle(g, note, Box{b.x, b.y + dp(94), b.w, dp(20)}, dp(12.5f), bad_ && !note_.empty() ? theme::kDanger : theme::kSoft);
        main(g, doneBox(), bought_ ? tr("Começar a criar") : tr("Voltar aos projetos"), Act::Done);
        if (browser) link(g, manageBox(), busy() ? tr("Um momento…") : tr("Recibos e cancelar"), Act::Manage);
        link(g, outMine(), tr("Sair da conta"), Act::SignOut);
        quiet(g, eraseMine(), eraseWord(), Act::Erase, true);
    }
    void drawWeb(Painter& g) const {
        const Box bar{0, 0, w_, dp(kBar)}, web = webBox();
        const bool pay = stage_ == Stage::Pay, sure = pay && till.sure(), stuck = failed();
        g.rrect(bar, 0, theme::kPaper);
        if (pressed(Act::Shut)) g.rrect(shutBox().inset(dp(4)), dp(theme::kKey), theme::kPress);
        g.icon(ui::path::kClose, shutBox(), dp(22), theme::kInk);
        if (view_.behind) g.icon(kBack, behindBox(), dp(20), pressed(Act::Behind) ? theme::kAccent : theme::kInk);
        if (view_.on) g.icon(kAgain, againBox(), dp(20), pressed(Act::Reload) ? theme::kAccent : theme::kInk);
        const float x = view_.behind ? dp(92) : dp(56), room = w_ - dp(56) - x;
        const std::string title = pay && till.paid() ? tr("Pagamento recebido") : sure ? tr("A confirmar o pagamento…") : pay ? tr("Pagamento seguro") : tr("As tuas compras");
        const std::string under = sure ? (last_ - sureAt_ > kSlow ? tr("Está a demorar: o Pro chega à tua conta assim que a loja confirmar") : tr("A abrir o Pro na tua conta…")) : pro::hostOf(view_.url.empty() ? till.url() : view_.url);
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
        const float pw = std::min(w_ - dp(48), dp(260)), ph = std::min(pw * 0.62f, web.h * 0.5f);
        show_.alone(g, font_, pay ? showcase::Brushes : showcase::Export, Box{(w_ - pw) * 0.5f, mid - dp(36) - ph, pw, ph}, dp(14));
        middle(g, pay ? tr("A abrir o pagamento…") : tr("A abrir as tuas compras…"), Box{dp(24), mid - dp(20), w_ - dp(48), dp(28)}, dp(16), theme::kStrong);
        if (pay) middle(g, std::string(plan_ ? tr("Por mês") : tr("Para sempre")) + ": " + kPrice[plan_], Box{dp(24), mid + dp(8), w_ - dp(48), dp(22)}, dp(13), theme::kSoft);
    }

    const float& density_;
    const font::Font& font_;
    float w_ = 0, h_ = 0;
    Stage stage_ = Stage::Login;
    int plan_ = 0, step_ = 0, ptr_ = -1;
    std::string email_, code_, note_;
    bool bad_ = false, typing_ = false, bought_ = false, asked_ = false, buying_ = false;
    typing::Field field_;
    Browser::View view_;
    Hit down_;
    showcase::Showcase show_;
    int64_t last_ = 0, popAt_ = -100000, sureAt_ = 0, enterAt_ = -100000, planAt_ = -100000, shakeAt_ = -100000, drawnAt_ = 0, eraseAt_ = -100000;
};

}  // namespace studio::counter
