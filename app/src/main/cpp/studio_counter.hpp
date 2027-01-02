// O balcão do Pro: entrar na conta (email e senha, ou Google), criar conta, recuperar a senha, escolher o plano, pagar sem sair da app, e o que se vê depois de ter o Pro.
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
                       Shut, Behind, Reload, Retry, Password, Reveal, Join, Forgot, Confirmed, Mail, Handle, Close };
struct Hit { Act a = Act::None; int i = 0; bool operator==(const Hit& o) const { return a == o.a && i == o.i; } };
struct Zone { Box box; Hit hit; };

class Counter {
public:
    enum class Stage : int { Offer, Login, Join, Check, Forgot, Reset, Pay, Mine, Desk, Start };  // Check: confirmar o email; Reset: a senha nova; Start: Google ou email
    static constexpr int64_t kPop = 420, kBurst = 900, kEnter = 460, kSlow = 25000, kFrame = 33, kHold = 1600, kDone = 480, kFocus = 220;

    pro::Account* account = nullptr;
    pro::Till till;
    Browser* browser = nullptr;                          // nulo: nesta versão não se compra nada
    std::function<void()> paste;                         // pede o que está copiado; chega por pasted()
    std::function<void(const std::string&)> outside;    // abre uma página no navegador do telemóvel (para o Google); nulo: sem Google
    std::function<bool(const std::string&)> googleSheet;  // abre a folha das contas do Google com este nonce; false ou nulo: vai-se pelo navegador
    bool calm = false;                                  // o Android pede para reduzir as animações: tudo aparece já no sítio

    Counter(const float& density, const font::Font& f) : density_(density), font_(f) {}

    void layout(int w, int h) { w_ = static_cast<float>(w); h_ = static_cast<float>(h); if (browsing() && browser) browser->place(webBox()); }
    /** [f]: a ferramenta que se quis usar, que é a primeira a mostrar-se. */
    void open(int f = 0) {
        stage_ = home();
        forAccount_ = accountDone_ = false;
        note_.clear(); bad_ = typing_ = bought_ = buying_ = reveal_ = false;
        forget();
        ptr_ = -1; down_ = {}; holdAt_ = -100000; then_ = nullptr;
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
    /** Acabou-se de escrever (a tecla de terminar, ou baixou-se o teclado): com tudo preenchido, segue. */
    void endTyping() {
        if (!typing_) return;
        typing_ = false;
        keep();
        if (ready()) submit();
    }
    /** O que se colou: no código, só os algarismos. */
    void pasted(const std::string& text) {
        if (stage_ != Stage::Check && stage_ != Stage::Reset) return;
        const std::string d = digits(text);
        if (d.size() < 6 || d.size() > 10) { say(tr("Não há nenhum código copiado"), true); return; }
        typing_ = false;
        code_ = d;
        if (ready()) submit();
    }
    /** Entrar a partir da Conta, nas Definições: [a] é o que se tocou lá (Google, Mail ou Join). Quando entra, volta-se lá (takeAccountDone). */
    void openAccount(Act a) {
        open(0);
        forAccount_ = true;
        stage_ = a == Act::Join ? Stage::Join : a == Act::Mail || !outside ? Stage::Login : Stage::Start;
        if (a == Act::Google && account) {
            if (googleSheet) { const std::string n = account->sheetNonce(); if (!n.empty() && googleSheet(n)) return; }
            viaBrowser();
        }
    }
    /** Entrou pela Conta: é hora de voltar às Definições. Lê-se uma vez. */
    bool takeAccountDone() { return std::exchange(accountDone_, false); }
    /** O ecrã de entrar está a ser usado (não há montra a mexer por trás). */
    bool signing() const { return stage_ == Stage::Start || stage_ == Stage::Login || stage_ == Stage::Join || stage_ == Stage::Check || stage_ == Stage::Forgot || stage_ == Stage::Reset; }
    /** O que se passou com a conta. */
    void told(pro::News n) {
        till.told(n);
        if (n == pro::News::None) return;
        switch (n) {
            case pro::News::On:
                note_.clear(); forget();
                if (forAccount_) { after([this] { accountDone_ = true; }); return; }
                if (!browsing()) after([this] { stage_ = Stage::Mine; popAt_ = last_; enter(); });
                return;
            case pro::News::In:  // entrou, ainda sem o Pro: se ia comprar, segue para o pagamento
                note_.clear(); forget();
                if (signing()) after([this] { if (forAccount_) { accountDone_ = true; return; } if (buying_ && browser) { buy(); return; } stage_ = Stage::Offer; enter(); });
                return;
            case pro::News::Changed:  // a senha nova ficou
                forget();
                if (!browsing()) after([this] { stage_ = pro::on() ? Stage::Mine : Stage::Offer; if (stage_ == Stage::Mine) popAt_ = last_; enter(); say(words(pro::News::Changed), false); });
                return;
            case pro::News::Recover:  // entrou pelo link do email: falta a senha nova
                forget();
                if (!browsing()) { stage_ = Stage::Reset; enter(); }
                note_.clear();
                return;
            case pro::News::Sent:  // foi um email: para confirmar a conta ou para a senha nova
                if (signing()) {
                    const bool reset = account && account->waiting() == "recovery";
                    const Stage to = reset ? Stage::Reset : Stage::Check;
                    const auto go = [this, reset, to] {
                        if (reset || stage_ != Stage::Check) code_.clear();
                        if (reset) password_.clear();
                        stage_ = to;
                        enter();
                        say(lang::with(tr("Enviámos um email para %"), {account ? account->asked() : email_}), false);
                    };
                    if (stage_ != to) after(go); else go();  // mudar de ecrã espera pelo visto no botão
                }
                return;
            case pro::News::Unconfirmed:  // a conta existe mas o email ainda não foi confirmado
                if (signing()) { stage_ = Stage::Check; code_.clear(); enter(); }
                say(words(n), true);
                return;
            case pro::News::Confirmed:  // o link do email confirmou a conta: falta entrar com a senha
                if (!browsing() && !signedIn()) { stage_ = password_.empty() ? Stage::Login : Stage::Check; enter(); }
                if (!password_.empty() && account && !account->working()) { submitAs(Stage::Login); return; }
                say(words(n), false);
                return;
            case pro::News::Refunded:  // a loja não vende a esta conta: não há página de pagamento nem "tentar outra vez"
                if (stage_ == Stage::Pay) leave();
                say(words(n), true);
                return;
            case pro::News::Taken:  // já há conta com este email: entra-se nela
                if (stage_ == Stage::Join) { stage_ = Stage::Login; enter(); }
                say(words(n), true, Act::Email);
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
                say(words(n), true, blamed(n));
                return;
        }
    }
    static const char* words(pro::News n) {
        switch (n) {
            case pro::News::On: return tr("O Pro está ativo na tua conta");
            case pro::News::Named: return tr("Nome mudado");
            case pro::News::Off: return tr("O Pro desta conta acabou");
            case pro::News::In: return tr("Entraste na tua conta");
            case pro::News::Wrong: return tr("Este código não está certo ou já passou do prazo");
            case pro::News::Denied: return tr("O email ou a senha não estão certos");
            case pro::News::Unconfirmed: return tr("Falta confirmar o email: abre o link que te enviámos ou escreve o código");
            case pro::News::Confirmed: return tr("Email confirmado: entra com a tua senha");
            case pro::News::Taken: return tr("Já há uma conta com este email: entra com a tua senha");
            case pro::News::Weak: { static std::string w; w = lang::with(tr("A senha precisa de pelo menos % letras ou números"), {std::to_string(pro::kShortest)}); return w.c_str(); }
            case pro::News::Same: return tr("A senha nova tem de ser diferente da antiga");
            case pro::News::Changed: return tr("A tua senha nova ficou guardada");
            case pro::News::Recover: return tr("Escolhe a tua senha nova");
            case pro::News::Link: return tr("Este link já não vale: pede outro email");
            case pro::News::Refunded: return tr("Esta conta já foi reembolsada duas vezes e não pode voltar a comprar o Pro");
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

    /** A folha do Google respondeu: com o token entra-se; sem conta no telemóvel ou com uma falha vai-se pelo navegador; se a pessoa desistiu, nada. */
    void sheetSaid(const std::string& token, bool quit) {
        if (!account) return;
        if (!token.empty()) { if (!account->withGoogle(token)) told(account->take()); return; }
        if (!quit) viaBrowser();
    }
    bool tick(int64_t t) {
        const bool was = spinning();
        {  // o botão de seguir encolhe até ser uma roda enquanto se espera, e volta se não deu
            const float want = signing() && busy() ? 1.f : 0.f, step = static_cast<float>(std::min<int64_t>(80, std::max<int64_t>(0, t - last_)));
            morph_ = calm ? want : want > morph_ ? std::min(want, morph_ + step / 240.f) : std::max(want, morph_ - step / 240.f);
        }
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
        if (!(signing() && (typing_ || !split())) && !(browsing() && (view_.ready || failed()))) show_.tick(t);
        if (alive() && t - drawnAt_ >= kFrame) redraw = true;
        if (redraw) drawnAt_ = t;
        const int step = static_cast<int>(t / 80);
        if ((was || spinning()) && step != step_) { step_ = step; redraw = true; }
        if (then_ && t - doneAt_ >= kDone) { const std::function<void()> go = std::move(then_); then_ = nullptr; go(); redraw = true; }
        if (down_.a == Act::Erase && ptr_ >= 0 && t - holdAt_ >= kHold && account) {  // segurou até ao fim: apaga
            down_ = {};
            asked_ = true;
            account->erase();
            redraw = true;
        }
        return redraw;
    }
    /** Há movimento no ecrã: trinta imagens por segundo chegam. */
    bool alive() const {
        return stage_ == Stage::Offer || stage_ == Stage::Mine || (signing() && !typing_ && split()) || (stage_ == Stage::Pay && !view_.ready && !failed()) ||
               last_ - shakeAt_ < 360 || last_ - enterAt_ < kEnter || then_ || down_.a == Act::Erase || (morph_ > 0.f && morph_ < 1.f) || last_ - focusAt_ < kFocus;
    }
    bool waiting() const { return browsing() || spinning() || then_; }

    /** O botão de voltar. false = sai-se daqui. */
    bool back() {
        if (typing_) { typing_ = false; keep(); return true; }
        if (browsing()) { if (view_.behind && browser) browser->back(); else leave(); return true; }
        if (managing_) { managing_ = false; return true; }
        if (busy()) return true;
        if (stage_ == Stage::Check) { stage_ = Stage::Join; note_.clear(); enter(); return true; }
        if (stage_ == Stage::Join || stage_ == Stage::Forgot || (stage_ == Stage::Reset && !recovering())) { stage_ = Stage::Login; note_.clear(); code_.clear(); enter(); return true; }
        if (forAccount_ && (stage_ == Stage::Start || (stage_ == Stage::Login && !outside))) return false;  // volta à Conta, nas Definições
        if (stage_ == Stage::Login && outside) { stage_ = Stage::Start; note_.clear(); enter(-1); return true; }
        if ((stage_ == Stage::Login || stage_ == Stage::Start) && home() == Stage::Offer) { stage_ = Stage::Offer; buying_ = false; note_.clear(); forget(); enter(); return true; }
        return false;
    }

    /** true = quer-se sair daqui. [action]: 0 desce, 1 move, 2 sobe, 3 cancela. */
    bool touch(int action, int id, float x, float y) {
        if (action == 0) {
            if (ptr_ >= 0) return false;
            ptr_ = id;
            down_ = at(x, y);
            holdAt_ = last_;
            return false;
        }
        if (id != ptr_ && action != 3) return false;
        if (action == 1) return false;
        const Hit h = std::exchange(down_, Hit{});
        ptr_ = -1;
        let_ = h; letAt_ = last_;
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
            if (browser) { for (int i = 0; i < kPlanCount; ++i) add(planBox(i), Act::Plan, i); add(buyBox(), Act::Buy); }
            else if (!signedIn()) add(buyBox(), Act::Login);
        } else if (signing()) {
            if (busy()) return z;
            if (typing_) {  // a escrever só se vê o campo, por cima do teclado
                add(slot(0), which_);
                if (which_ == Act::Password) add(eyeBox(slot(0)), Act::Reveal);
                else if (!field_.text.empty()) add(typing::Field::clearBox(slot(0), density_), Act::Clear);
                return z;
            }
            if (stage_ == Stage::Start) {
                add(googleBox(), Act::Google); add(mailBox(), Act::Mail); add(joinBox(), Act::Join);
                return z;
            }
            const std::vector<Act> f = fields();
            for (size_t i = 0; i < f.size(); ++i) {
                add(slot(static_cast<int>(i)), f[i]);
                if (f[i] == Act::Password) add(eyeBox(slot(static_cast<int>(i))), Act::Reveal);
            }
            if (stage_ == Stage::Check) {
                add(pasteBox(), Act::Paste);
                add(goBox(), Act::Enter);
            } else add(goBox(), stage_ == Stage::Reset ? Act::Enter : Act::Send);
            for (int i = 0; i < 2; ++i) if (const Act a = linkOf(i); a != Act::None) add(linkBox(i), a);
        } else {
            for (int i = 0; i < showcase::kFeatures; ++i) add(showcase::Showcase::cell(stripBox(), i, density_), Act::Show, i);
            add(doneBox(), Act::Done);
            if (browser && stage_ == Stage::Mine) add(planCard(), Act::Handle);  // o cartão do plano abre "Gerir plano"
            if (managing_ && stage_ == Stage::Mine) {
                add(Box{0, 0, w_, h_}, Act::Close);  // fora do painel fecha
                add(handleBox(), Act::None);
                add(closeBox(), Act::Close);
                for (int i = 0; i < handleRows(); ++i) add(handleRow(i), Act::Manage, i);
            }
        }
        return z;
    }
    Box boxOf(Act a, int i = 0) const { for (const Zone& z : zones()) if (z.hit == Hit{a, i}) return z.box; return {}; }

    void draw(Painter& g) const {
        if (browsing()) { drawWeb(g); return; }
        g.icon(kBack, backBox(), dp(20), pressed(Act::Leave) ? theme::kAccent : theme::kInk);
        if (stage_ == Stage::Offer) drawOffer(g);
        else if (signing()) drawSign(g);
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
    /** Os planos, pela ordem dos cartões (o dono em 01/01/2027: mensal e anual, sem compra única). O preço é o que a loja cobra; a poupança do
     *  anual calcula-se daqui, não se escreve à mão. */
    struct Plan { const char* id; const char* name; const char* renews; double price; const char* per; };
    static constexpr Plan kPlans[2] = {{"anual", "Anual", "Renova todos os anos", 24.99, "por ano"}, {"mensal", "Mensal", "Renova todos os meses, cancelas quando quiseres", 2.99, "por mês"}};
    static constexpr int kPlanCount = 2;
    /** "24,99" (ou "24.99" em inglês). */
    static std::string money(double v) {
        char b[24];
        std::snprintf(b, sizeof b, "%.2f", v);
        std::string s = b;
        if (lang::now() != lang::kEnglish) for (char& c : s) if (c == '.') c = ',';
        return s;
    }
    /** Quanto se poupa no anual em relação a doze meses, em %, arredondado para baixo; 0 se não se poupa. */
    static int saved() { const double year = kPlans[1].price * 12.0; return year > kPlans[0].price ? static_cast<int>((1.0 - kPlans[0].price / year) * 100.0) : 0; }
    /** O total que se cobra no plano [i], com a unidade: "24,99 USD por ano". */
    static std::string total(int i) { return lang::with(tr("% USD"), {money(kPlans[i].price)}) + " " + tr(kPlans[i].per); }

    float dp(float v) const { return v * density_; }
    bool signedIn() const { return account && account->signedIn(); }
    bool recovering() const { return account && account->recovering(); }
    Stage home() const { return recovering() ? Stage::Reset : pro::on() ? Stage::Mine : (browser || signedIn()) ? Stage::Offer : entry(); }
    /** Por onde se entra: com o Google há uma escolha primeiro, como nas apps que se usam todos os dias; sem ele, o email logo. */
    Stage entry() const { return outside ? Stage::Start : Stage::Login; }
    /** O Google pelo navegador do telemóvel (sem folha, ou quando ela não pôde). */
    void viaBrowser() { if (account && outside) { const std::string link = account->google(); if (!link.empty()) { note_.clear(); outside(link); } } }
    bool busy() const { return (account && account->working() && asked_) || then_ != nullptr; }
    /** Mostra o visto no botão e só depois muda de ecrã. */
    void after(std::function<void()> go) { doneAt_ = last_; then_ = std::move(go); }
    bool failed() const { return stage_ == Stage::Pay && (till.stage() == pro::Till::Stage::NoNet || till.stage() == pro::Till::Stage::Later); }
    bool spinning() const { return browsing() ? !failed() && (!view_.ready || till.sure()) : busy(); }
    void say(const std::string& s, bool bad, Act blame = Act::None) { note_ = s; bad_ = bad; blame_ = blame; if (bad) shakeAt_ = last_; }
    /** O campo que um aviso diz estar mal (None: todos). */
    static Act blamed(pro::News n) {
        switch (n) {
            case pro::News::BadEmail: case pro::News::Taken: return Act::Email;
            case pro::News::Weak: case pro::News::Same: return Act::Password;
            case pro::News::Wrong: return Act::Code;
            default: return Act::None;
        }
    }
    /** Um ecrã novo: as peças entram uma a uma; [from] 1 = vêm da direita (seguir), -1 = da esquerda (voltar). */
    void enter(int from = 1) { enterAt_ = last_; from_ = from; }
    void shutWeb() { if (browser) browser->shut(); view_ = {}; }
    static std::string digits(const std::string& s) { std::string d; for (const char c : s) if (c >= '0' && c <= '9') d += c; return d; }
    /** O que estava a ser escrito fica, ao sair do campo. A senha fica só na memória, nunca no disco. */
    void keep() {
        if (which_ == Act::Email) email_ = field_.value();
        else if (which_ == Act::Password) password_ = field_.text;
        else if (which_ == Act::Code) code_ = digits(field_.value());
        if (which_ == Act::Password) field_.clear();
    }
    /** Esquece a senha e o código. */
    void forget() {
        password_.assign(password_.size(), '\0');
        password_.clear();
        code_.clear();
        if (which_ == Act::Password) { field_.clear(); typing_ = false; }
        reveal_ = false;
    }
    /** Os campos de cada ecrã, de cima para baixo. */
    std::vector<Act> fields() const {
        switch (stage_) {
            case Stage::Login: case Stage::Join: return {Act::Email, Act::Password};
            case Stage::Check: return {Act::Code};
            case Stage::Forgot: return {Act::Email};
            case Stage::Reset: return recovering() ? std::vector<Act>{Act::Password} : std::vector<Act>{Act::Code, Act::Password};
            default: return {};
        }
    }
    /** As ligações por baixo do botão principal. */
    Act linkOf(int i) const {
        static const Act login[3] = {Act::Forgot, Act::Join, Act::None}, join[3] = {Act::Login, Act::None, Act::None},
                         check[3] = {Act::Confirmed, Act::Again, Act::Other}, forgot[3] = {Act::Login, Act::None, Act::None},
                         reset[3] = {Act::Again, Act::Login, Act::None}, none[3] = {Act::None, Act::None, Act::None};
        const Act* l = stage_ == Stage::Login ? login : stage_ == Stage::Join ? join : stage_ == Stage::Check ? check : stage_ == Stage::Forgot ? forgot
                     : stage_ == Stage::Reset && !recovering() ? reset : none;
        return i >= 0 && i < 3 ? l[i] : Act::None;
    }
    int links() const { int n = 0; while (n < 3 && linkOf(n) != Act::None) ++n; return n; }
    /** O que se escreveu chega para seguir sem tocar no botão. */
    bool ready() const {
        switch (stage_) {
            case Stage::Login: return !email_.empty() && !password_.empty();
            case Stage::Join: return !email_.empty() && pro::goodPassword(password_);
            case Stage::Check: return code_.size() >= 6;
            case Stage::Forgot: return !email_.empty();
            case Stage::Reset: return (recovering() || code_.size() >= 6) && pro::goodPassword(password_);
            default: return false;
        }
    }
    void submit() { submitAs(stage_); }
    void submitAs(Stage st) {
        if (!account) return;
        note_.clear();
        const bool email = st == Stage::Login || st == Stage::Join || st == Stage::Forgot;
        const std::string mail = st == Stage::Login && email_.empty() ? account->asked() : email_;
        if (email && pro::cleanEmail(mail).empty()) { if (mail.empty()) type(Act::Email); else say(words(pro::News::BadEmail), true, Act::Email); return; }
        if ((st == Stage::Check || (st == Stage::Reset && !recovering())) && code_.size() < 6) { if (code_.empty()) type(Act::Code); else say(words(pro::News::Wrong), true, Act::Code); return; }
        if ((st == Stage::Login || st == Stage::Join || st == Stage::Reset) && password_.empty()) { type(Act::Password); return; }
        if ((st == Stage::Join || st == Stage::Reset) && !pro::goodPassword(password_)) { say(words(pro::News::Weak), true, Act::Password); return; }
        asked_ = true;
        bool ok = false;
        switch (st) {
            case Stage::Login: ok = account->signIn(mail, password_); break;
            case Stage::Join: ok = account->signUp(mail, password_); break;
            case Stage::Check: ok = account->confirm(code_); break;
            case Stage::Forgot: ok = account->forgot(mail); break;
            case Stage::Reset: ok = recovering() ? account->setPassword(password_) : account->reset(code_, password_); break;
            default: break;
        }
        if (!ok) told(account->take());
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
        if (!signedIn()) { stage_ = entry(); note_ = tr("Entra para o Pro ficar na tua conta"); bad_ = false; enter(); return; }
        stage_ = Stage::Pay;
        view_ = {};
        sureAt_ = 0;
        static constexpr const char* kSpoken[lang::kTongues] = {"pt-PT", "en", "es"};
        const uint32_t c = theme::kBack;
        const bool dark = (c >> 16 & 255) + (c >> 8 & 255) + (c & 255) < 384;
        till.account = account;
        till.start(kPlans[plan_].id, kSpoken[lang::now()], dark);
    }
    Hit at(float x, float y) const {
        const std::vector<Zone> z = zones();
        for (size_t i = z.size(); i-- > 0;) { const Box& b = z[i].box; if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return z[i].hit; }
        return {};
    }
    bool pressed(Act a, int i = 0) const { return down_ == Hit{a, i}; }
    void type(Act a) {
        if (typing_ && which_ == a) { ++field_.serial; return; }
        if (typing_) keep();
        which_ = a;
        field_.digits = a == Act::Code;
        field_.email = a == Act::Email;
        field_.secret = a == Act::Password;
        field_.shown = reveal_;
        field_.limit = a == Act::Code ? 10 : a == Act::Password ? 72 : 120;
        field_.set(a == Act::Code ? code_ : a == Act::Password ? password_ : email_);
        if (!typing_) focusAt_ = last_;
        typing_ = true;
        note_.clear();
    }
    bool tap(const Hit& h) {
        if (typing_ && h.a != which_ && h.a != Act::Clear && h.a != Act::Reveal) { typing_ = false; keep(); }
        switch (h.a) {
            case Act::Leave: return !back();
            case Act::Done: return true;
            case Act::Plan: if (plan_ != h.i) { was_ = plan_; plan_ = h.i; planAt_ = last_; } break;
            case Act::Show: show_.pick(h.i); break;
            case Act::Buy: buy(); break;
            case Act::Login: if (!signing()) { buying_ = false; stage_ = entry(); } else stage_ = Stage::Login; note_.clear(); code_.clear(); enter(); break;
            case Act::Mail: stage_ = Stage::Login; note_.clear(); enter(); break;
            case Act::Join: stage_ = Stage::Join; note_.clear(); password_.clear(); reveal_ = false; enter(); break;  // uma conta nova pede uma senha escolhida agora
            case Act::Forgot: stage_ = Stage::Forgot; note_.clear(); password_.clear(); enter(); break;
            case Act::Email: case Act::Password: case Act::Code: type(h.a); break;
            case Act::Reveal: reveal_ = !reveal_; field_.shown = reveal_; break;
            case Act::Clear: field_.clear(); break;
            case Act::Send: submit(); break;
            case Act::Confirmed: submitAs(Stage::Login); break;
            case Act::Google:
                if (!account) break;
                if (googleSheet) { const std::string n = account->sheetNonce(); if (!n.empty() && googleSheet(n)) { note_.clear(); break; } }
                viaBrowser();
                break;
            case Act::Paste: if (paste) paste(); break;
            case Act::Enter: submit(); break;
            case Act::Again:  // o mesmo email outra vez
                if (!account) break;
                asked_ = true;
                if (!(stage_ == Stage::Reset ? account->forgot(account->asked()) : account->resend())) told(account->take());
                break;
            case Act::Other: stage_ = Stage::Join; code_.clear(); note_.clear(); enter(); break;
            case Act::SignOut: if (account) { account->signOut(); told(account->take()); } break;
            case Act::Erase: say(tr("Segura o botão até encher para apagar a conta"), false); break;  // um toque não apaga
            case Act::Manage: if (account && !account->working()) { asked_ = true; managing_ = false; account->receipts(); } break;  // recibos e cancelar estão na página da loja
            case Act::Handle: managing_ = true; manageAt_ = last_; break;
            case Act::Close: managing_ = false; break;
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
    Box offer() const { const float bw = std::min(dp(808), w_ - dp(48)), y = dp(56); return Box{std::round((w_ - bw) * 0.5f), y, bw, std::max(dp(282), h_ - y - dp(10))}; }
    /** A altura da gravação: 2 por 1, o maior que cabe com a frase e a tira por baixo. */
    float filmH() const { const Box b = offer(); return std::floor(std::max(dp(80), std::min(b.w * 0.28f, b.h - dp(52 + 52 + 12)))); }
    Box stageBox() const { const Box b = offer(); const float v = filmH(); return Box{b.x, b.y, 2 * v, v + dp(52)}; }
    Box stripBox() const { const Box s = stageBox(); return Box{s.x, s.y + s.h + dp(8), s.w, dp(52)}; }
    Box right() const { const Box s = stageBox(), b = offer(); const float x = s.x + s.w + dp(28); return Box{x, b.y, b.x + b.w - x, std::min(b.h, dp(290))}; }
    Box planBox(int i) const { const Box b = right(); return Box{b.x, b.y + dp(10) + dp(82) * static_cast<float>(i), b.w, dp(72)}; }
    Box buyBox() const { const Box b = right(); return browser ? Box{b.x, b.y + dp(10) + dp(82) * static_cast<float>(kPlanCount) + dp(6), b.w, dp(56)} : Box{b.x, b.y + dp(150), b.w, dp(52)}; }
    Box haveBox() const { const Box b = right(); return Box{b.x, b.y + dp(246), b.w, dp(36)}; }
    /** Quem já entrou: o email, e Sair / Apagar a conta, por baixo do botão. */
    Box whoRow() const { const Box b = right(); return Box{b.x, b.y + dp(browser ? 236 : 222), b.w, dp(18)}; }
    Box outBox() const { const Box r = whoRow(); return Box{r.x, r.y + dp(22), r.w * 0.4f, dp(34)}; }
    Box eraseBox() const { const Box r = whoRow(); return Box{r.x + r.w * 0.4f, r.y + dp(22), r.w * 0.6f, dp(34)}; }
    Box sheet() const { Box b = body(460, 260); b.y = dp(56); return b; }
    /** Deitado, os ecrãs da conta ficam como o dos planos: a montra à esquerda, no mesmo sítio, e o formulário no lugar dos planos. */
    bool split() const { return w_ >= dp(640) && h_ >= dp(300); }
    Box form() const {
        if (!split()) return sheet();
        // a conta já não vive no Pro: o formulário fica sozinho, ao meio do ecrã (a escrever, um pouco mais largo, por cima do teclado)
        const float w = std::min(dp(typing_ ? 560 : 440), w_ - dp(96)), y = dp(typing_ ? 60 : 52);
        return Box{std::floor((w_ - w) * 0.5f), y, w, std::max(dp(200), h_ - y - dp(12))};
    }
    /** Há uma frase por cima dos campos (para onde foi o email, o que fazer). */
    bool about() const { return stage_ == Stage::Check || stage_ == Stage::Forgot || stage_ == Stage::Reset; }
    /** Por cima dos campos, ao meio: o que se está a fazer (só deitado, e não a escrever). */
    const char* heading() const { return typing_ || !split() ? nullptr : stage_ == Stage::Login ? tr("Entra com o email") : stage_ == Stage::Join ? tr("Cria a tua conta") : nullptr; }
    /** A altura do que se mostra no formulário, para o pôr ao meio do espaço dele. */
    float block() const {
        if (stage_ == Stage::Start) return dp(kStartH);
        const int rows = links() == 3 && split() ? 2 : links() > 0 ? 1 : 0;
        return dp(about() ? 28 : 0) + dp(heading() ? 54 : 0) + dp(kRow) * static_cast<float>(std::max<size_t>(1, fields().size())) + dp(kFieldH) + dp(6) + dp(32) * static_cast<float>(rows) + dp(26);
    }
    /** Onde começa: ao meio do formulário; a escrever, em cima, onde o teclado não chega. */
    float top() const { const Box f = form(); return typing_ ? f.y : f.y + std::max(0.f, std::floor((f.h - block()) * 0.5f)); }
    Box slot(int i) const { const Box b = form(); return Box{b.x, top() + dp(about() ? 28 : 0) + dp(heading() ? 54 : 0) + dp(kRow) * static_cast<float>(i), b.w, dp(kFieldH)}; }
    Box eyeBox(const Box& f) const { return Box{f.x + f.w - dp(50), f.y, dp(44), f.h}; }
    Box goBox() const {
        const Box s = slot(static_cast<int>(std::max<size_t>(1, fields().size())));
        if (stage_ == Stage::Check) { const Box p = pasteBox(); return Box{p.x + p.w + dp(10), s.y, s.x + s.w - p.x - p.w - dp(10), s.h}; }
        return s;
    }
    Box pasteBox() const { const Box s = slot(1); return Box{s.x, s.y, std::floor(s.w * 0.34f), s.h}; }
    Box linkBox(int i) const {
        const Box g = goBox(), b = form();
        const int n = std::max(1, links());
        const float w = b.w / static_cast<float>(n);
        return n == 3 && split() ? Box{b.x + (i % 2) * b.w * 0.5f, g.y + g.h + dp(4) + dp(30) * static_cast<float>(i / 2), b.w * 0.5f, dp(30)}  // estreito: duas linhas
                                 : Box{b.x + w * static_cast<float>(i), g.y + g.h + dp(4), w, dp(32)};
    }
    /** A primeira escolha: Google, email, ou criar conta. */
    Box googleBox() const { const Box f = form(); return Box{f.x, top() + dp(58), f.w, dp(kFieldH)}; }
    Box mailBox() const { const Box f = form(); return Box{f.x, top() + dp(58 + kRow), f.w, dp(kFieldH)}; }
    Box joinBox() const { const Box f = form(); return Box{f.x, top() + dp(58 + 2 * kRow), f.w, dp(36)}; }
    /** Onde vai o aviso. */
    float noteY() const {
        const Box l = linkBox(std::max(0, links() - 1));
        return std::min(h_ - dp(10), (stage_ == Stage::Start ? joinBox().y + joinBox().h : l.y + l.h) + dp(18));
    }
    /** O lado direito de quem tem o Pro: um bloco de 270 dp, ao meio da altura que houver. */
    Box mine() const { const Box r = right(), o = offer(); const float h = dp(270); return Box{r.x, o.y + std::max(0.f, std::floor((std::min(o.h, dp(330)) - h) * 0.5f)), r.w, h}; }
    Box planCard() const { const Box b = mine(); return Box{b.x, b.y + dp(134), b.w, dp(62)}; }
    Box doneBox() const { const Box b = mine(); return Box{b.x, b.y + dp(210), b.w, dp(52)}; }

    Box outMine() const { const Box b = mine(); return browser ? Box{b.x + b.w * 0.5f, b.y + dp(214), b.w * 0.5f, dp(36)} : Box{b.x, b.y + dp(214), b.w, dp(36)}; }
    Box eraseMine() const { const Box b = mine(); return Box{b.x, b.y + dp(252), b.w, dp(30)}; }
    Box shutBox() const { return Box{dp(4), dp(4), dp(44), dp(44)}; }
    Box behindBox() const { return Box{dp(48), dp(4), dp(40), dp(44)}; }
    Box againBox() const { return Box{w_ - dp(48), dp(4), dp(44), dp(44)}; }
    Box retryBox() const { return Box{(w_ - dp(220)) * 0.5f, dp(kBar) + (h_ - dp(kBar)) * 0.5f + dp(44), dp(220), dp(46)}; }

    // ---------- desenhar ----------

    /** Cada peça entra pouco depois da anterior; [far] é de onde vem. */
    float slide(int order, float far) const { return far * (1.f - rise(order)); }
    /** Quanto já entrou a peça [order] (0 a 1), pela curva que desacelera com ênfase (a do Material 3): sai depressa e pousa devagar. */
    float rise(int order) const {
        if (calm) return 1.f;
        const float u = std::min(1.f, std::max(0.f, (static_cast<float>(last_ - enterAt_) - 40.f * static_cast<float>(order)) / static_cast<float>(kEnter - 160)));
        return settle(u);
    }
    /** A curva de Bézier (0,05 0,7 0,1 1). */
    static float settle(float u) {
        float t = u;
        for (int i = 0; i < 6; ++i) {  // x(t) = u, por Newton
            const float a = 1.f - t, x = 3 * a * a * t * 0.05f + 3 * a * t * t * 0.1f + t * t * t, dx = 3 * a * a * 0.05f + 6 * a * t * (0.1f - 0.05f) + 3 * t * t * (1.f - 0.1f);
            if (dx < 1e-4f) break;
            t = std::min(1.f, std::max(0.f, t - (x - u) / dx));
        }
        const float a = 1.f - t;
        return 3 * a * a * t * 0.7f + 3 * a * t * t + t * t * t;
    }
    /** [c] com a transparência multiplicada por [k]. */
    static uint32_t faded(uint32_t c, float k) { return (c & 0xFFFFFFu) | static_cast<uint32_t>(static_cast<float>(c >> 24) * std::min(1.f, std::max(0.f, k)) + 0.5f) << 24; }
    /** Uma peça do formulário a entrar: vem de lado ([from_]) e aparece. */
    Box arriving(Box b, int order) const { b.x += from_ * dp(36) * (1.f - rise(order)); return b; }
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
        if (then_ && strong && spin) {  // acabou bem: o botão fica com um visto, que cresce, antes de mudar de ecrã
            const float u = std::min(1.f, static_cast<float>(last_ - doneAt_) / 220.f), v = u - 1.f, r = dp(11) * (1.f + 2.7f * v * v * v + 1.7f * v * v);
            g.rrect(b, dp(theme::kKey), theme::kBlue);
            ui::sign(g, ui::Sign::Check, Box{b.x + b.w * 0.5f - r, b.y + b.h * 0.5f - r, 2 * r, 2 * r}, r * 1.6f, theme::kWhite);
            return;
        }
        g.rrect(b, dp(theme::kKey), pressed(a) ? theme::kActive : strong ? theme::kBlue : theme::kCell);
        if (strong && !spin && !signing()) {  // um brilho que passa de vez em quando
            const float u = static_cast<float>(last_ % 3600) / 700.f, x = b.x - dp(40) + (b.w + dp(60)) * u;
            if (u < 1.f) { g.clip(Box{b.x + dp(3), b.y, b.w - dp(6), b.h}); g.fresh({4, x, b.y + b.h, x + dp(16), b.y, x + dp(40), b.y, x + dp(24), b.y + b.h}, 0x30FFFFFFu); g.unclip(); }
        }
        const uint32_t ink = strong ? theme::kWhite : theme::kStrong;
        const float size = fits(s, dp(b.h > dp(48) ? 16.f : 14.5f), b.w - dp(spin ? 60 : 24)), wide = font_.width(s, size) + (spin ? dp(28) : 0.f), x = b.x + (b.w - wide) * 0.5f;
        if (spin) spinner(g, x + dp(9), b.y + b.h * 0.5f, dp(8), ink);
        g.text(font_, s, x + (spin ? dp(28) : 0.f), b.y + b.h * 0.5f + size * 0.36f, size, ink);
    }
    void link(Painter& g, const Box& b, const std::string& s, Act a) const {
        if (pressed(a)) g.rrect(b, signing() ? b.h * 0.5f : dp(theme::kKey), theme::kPress);
        middle(g, s, Box{b.x + dp(6), b.y, b.w - dp(12), b.h}, dp(signing() ? 13.5f : 13.f), signing() ? (a == Act::Join || a == Act::Confirmed ? theme::kBlue : theme::kSoft) : theme::kInk);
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
    std::string eraseWord() const { return pressed(Act::Erase) ? tr("Continua a segurar…") : tr("Apagar a conta"); }
    /** Apagar a conta enche-se enquanto se segura (vermelho, da esquerda para a direita). */
    void eraseKey(Painter& g, const Box& b) const {
        if (pressed(Act::Erase)) {
            const float u = std::min(1.f, static_cast<float>(last_ - holdAt_) / static_cast<float>(kHold));
            g.rrect(b, dp(theme::kKey), theme::kPress);
            g.clip(Box{b.x, b.y, b.w * u, b.h});
            g.rrect(b, dp(theme::kKey), (theme::kDanger & 0xFFFFFFu) | 0x50000000u);
            g.unclip();
        }
        middle(g, eraseWord(), Box{b.x + dp(4), b.y, b.w - dp(8), b.h}, dp(12.5f), theme::kDanger);
    }
    /** Uma mola: de 0 a 1 em [ms] desde o toque, a passar um pouco e a voltar. [period] em segundos por oscilação, [damp] de 0 (sem travão) a 1. */
    float spring(float ms, float period, float damp) const {
        if (calm || ms >= 2500.f) return 1.f;
        const float t = std::max(0.f, ms) / 1000.f, w = 6.2831853f / period, z = damp;
        const float wd = w * std::sqrt(std::max(0.01f, 1.f - z * z));
        return 1.f - std::exp(-z * w * t) * (std::cos(wd * t) + z * w / wd * std::sin(wd * t));
    }
    /** O cartão do plano [i], a entrar (sobe em mola, um de cada vez) e a responder ao dedo (afunda ao tocar, volta a saltar ao largar). */
    Box card(int i) const { return arrivingOffer(pushed(planBox(i), Act::Plan, i), 1 + i); }
    Box arrivingOffer(Box b, int order) const {
        if (calm) return b;
        const float k = spring(static_cast<float>(last_ - enterAt_) - 70.f * static_cast<float>(order), 0.5f, 0.6f);
        b.y += dp(34) * (1.f - k);
        return b;
    }
    /** Afundado enquanto o dedo está em cima; ao largar, volta com um pequeno salto. */
    Box pushed(Box b, Act a, int i = 0) const {
        float k = 0.f;
        if (pressed(a, i)) k = 1.f;
        else if (let_ == Hit{a, i}) k = 1.f - spring(static_cast<float>(last_ - letAt_), 0.32f, 0.35f);
        if (calm) k = pressed(a, i) ? 1.f : 0.f;
        const float dx = b.w * 0.018f * k, dy = b.h * 0.05f * k;
        return Box{b.x + dx, b.y + dy, b.w - 2 * dx, b.h - 2 * dy};
    }
    /** O botão principal do Pro: uma luz que corre devagar por dentro dele sem parar, um halo que respira por baixo, e o total do plano escolhido,
     *  que rola para cima quando se muda de plano. */
    void buyKey(Painter& g, Box b) const {
        b = pushed(b, Act::Buy);
        const float r = b.h * 0.5f, breath = calm ? 0.5f : 0.5f + 0.5f * std::sin(static_cast<float>(last_ % 2600) / 2600.f * 6.2831853f);
        keyShadow(g, b, Act::Buy, breath);  // a sombra, suave, que respira
        g.rrect(b, r, pressed(Act::Buy) ? theme::kActive : theme::kBlue);
        if (!calm) glow(g, b);  // a luz que atravessa o botão, e volta
        const float cx = b.x + b.w * 0.5f;
        const std::string word = tr("Continuar");
        g.text(font_, word, cx - font_.width(word, dp(16)) * 0.5f, b.y + dp(25), dp(16), theme::kWhite);
        const float roll = spring(static_cast<float>(last_ - planAt_), 0.5f, 0.75f);  // o total novo vem de baixo, o antigo sai por cima
        g.clip(Box{b.x, b.y + dp(30), b.w, b.h - dp(32)});
        const std::string now = total(plan_), before = total(was_);
        const float y = b.y + dp(45);
        if (roll < 1.f && was_ != plan_) g.text(font_, before, cx - font_.width(before, dp(12)) * 0.5f, y - dp(16) * roll, dp(12), faded(theme::kWhite, 0.8f * (1.f - roll)));
        g.text(font_, now, cx - font_.width(now, dp(12)) * 0.5f, y + dp(16) * (1.f - roll), dp(12), faded(theme::kWhite, 0.85f * std::min(1.f, roll * 1.4f)));
        g.unclip();
    }
    void drawOffer(Painter& g) const {
        g.text(font_, "Animation Studio Pro", dp(54), dp(34), dp(20), theme::kStrong);
        drawShow(g);
        if (browser) {
            // a moldura azul salta de um cartão para o outro como uma mola (passa um pouco e volta), e o cartão escolhido acende
            const float go = spring(static_cast<float>(last_ - planAt_), 0.62f, 0.55f);
            for (int i = 0; i < kPlanCount; ++i) {
                const Box p = card(i);
                const bool on = i == plan_;
                g.rrect(p, dp(16), on ? theme::kCell : theme::kPaper);
            }
            {
                const Box a = card(was_), z = card(plan_);
                const Box f{z.x, a.y + (z.y - a.y) * go, z.w, a.h + (z.h - a.h) * go};
                g.border(f.inset(-dp(1)), dp(17), dp(2.5f), theme::kBlue);
                g.border(f.inset(-dp(5)), dp(21), dp(4), faded(theme::kBlue, 0.16f));  // o brilho à volta
            }
            for (int i = 0; i < kPlanCount; ++i) {
                const Box p = card(i);
                const bool on = i == plan_;
                const float cx = p.x + dp(28), cy = p.y + p.h * 0.5f;
                if (on) check(g, cx, cy, dp(11) * std::max(0.2f, spring(static_cast<float>(last_ - planAt_), 0.45f, 0.4f)));
                else g.border(Box{cx - dp(11), cy - dp(11), dp(22), dp(22)}, dp(11), dp(1.75f), theme::kSoft);
                const std::string name = tr(kPlans[i].name), price = money(kPlans[i].price), unit = lang::with(tr("USD %"), {tr(kPlans[i].per)});
                const std::string about = i == 0 && saved() > 0 ? lang::with(tr("% USD por mês, renova todos os anos"), {money(kPlans[0].price / 12.0)}) : std::string(tr(kPlans[i].renews));
                const float sum = dp(26), wide = std::max(font_.width(price, sum), font_.width(unit, dp(11))), left = p.x + dp(54), space = p.w - dp(54 + 16 + 12) - wide, end = p.x + p.w - dp(18);
                const uint32_t ink = on ? theme::kStrong : theme::kInk;
                g.text(font_, name, left, p.y + dp(31), fits(name, dp(17), space), ink);
                g.text(font_, about, left, p.y + dp(52), fits(about, dp(12), space), theme::kSoft);
                g.text(font_, price, end - font_.width(price, sum), p.y + dp(37), sum, ink);
                g.text(font_, unit, end - font_.width(unit, dp(11)), p.y + dp(55), dp(11), theme::kSoft);
                if (i == 0 && saved() > 0) {  // a poupança, numa pílula presa ao canto do cartão
                    const std::string tag = lang::with(tr("Poupas %"), {std::to_string(saved()) + "%"});
                    const float tw = font_.width(tag, dp(11)) + dp(16);
                    const Box t{p.x + p.w - tw - dp(16), p.y - dp(10), tw, dp(20)};
                    g.rrect(t, dp(10), theme::kBlue);
                    g.text(font_, tag, t.x + dp(8), t.y + dp(14), dp(11), theme::kWhite);
                }
            }
            buyKey(g, arrivingOffer(buyBox(), kPlanCount + 1));
            if (!signedIn()) {
                const std::string safe = pro::trial() ? tr("Modo de testes: nada se paga a sério") : tr("Pagamento seguro");
                const Box b = moved(buyBox(), slide(4, dp(60)));
                const float size = fits(safe, dp(12), b.w - dp(30)), x = b.x + (b.w - font_.width(safe, size) - dp(18)) * 0.5f, y = b.y + b.h + dp(20);
                g.icon(kLock, Box{x, y - dp(11.5f), dp(14), dp(14)}, dp(14), theme::kSoft);
                g.text(font_, safe, x + dp(18), y, size, theme::kSoft);
            }
        } else {
            const Box r = right();
            story(g, tr("O Pro fica na tua conta. Entra para o abrir aqui."), r.x, r.y + dp(40), dp(15), r.w, theme::kStrong);
            if (!signedIn()) main(g, moved(buyBox(), slide(3, dp(60))), tr("Entrar"), Act::Login);
        }
        if (!note_.empty()) middle(g, note_, Box{right().x, offer().y + offer().h + dp(4), right().w, dp(20)}, dp(12), bad_ ? theme::kDanger : theme::kInk);
    }
    float nudge() const { const float since = static_cast<float>(last_ - shakeAt_); return !calm && since < 360 ? std::sin(since * 0.055f) * dp(7) * (1.f - since / 360.f) : 0.f; }
    static constexpr const char* kEye = "M12 4.5C7 4.5 2.73 7.61 1 12c1.73 4.39 6 7.5 11 7.5s9.27-3.11 11-7.5c-1.73-4.39-6-7.5-11-7.5zM12 17c-2.76 0-5-2.24-5-5s2.24-5 5-5 5 2.24 5 5-2.24 5-5 5zm0-8c-1.66 0-3 1.34-3 3s1.34 3 3 3 3-1.34 3-3-1.34-3-3-3z";
    static constexpr const char* kEyeOff = "M12 7c2.76 0 5 2.24 5 5 0 .65-.13 1.26-.36 1.83l2.92 2.92c1.51-1.26 2.7-2.89 3.43-4.75-1.73-4.39-6-7.5-11-7.5-1.4 0-2.74.25-3.98.7l2.16 2.16C10.74 7.13 11.35 7 12 7zM2 4.27l2.28 2.28.46.46C3.08 8.3 1.78 10.02 1 12c1.73 4.39 6 7.5 11 7.5 1.55 0 3.03-.3 4.38-.84l.42.42L19.73 22 21 20.73 3.27 3 2 4.27zM7.53 9.8l1.55 1.55c-.05.21-.08.43-.08.65 0 1.66 1.34 3 3 3 .22 0 .44-.03.65-.08l1.55 1.55c-.67.33-1.41.53-2.2.53-2.76 0-5-2.24-5-5 0-.79.2-1.53.53-2.2zm4.31-.78l3.15 3.15.02-.16c0-1.66-1.34-3-3-3l-.17.01z";
    const char* hintOf(Act a) const {
        if (a == Act::Email) return tr("o teu email");
        if (a == Act::Password) return stage_ == Stage::Join ? tr("escolhe uma senha") : stage_ == Stage::Reset ? tr("a senha nova") : tr("a senha");
        return "00000000";
    }
    /** Um campo: arredondado como os botões, com o ícone à esquerda. Ao tocar ganha a cor de ação (contorno e um halo que cresce), o nome sobe para
     *  cima do que se escreve, e um email bem escrito ganha um visto. Errado, fica vermelho e treme (nudge), com o motivo escrito por baixo. */
    void field(Painter& g, const Box& f, Act a) const {
        const bool secret = a == Act::Password, open = typing_ && which_ == a;
        const std::string& value = open ? field_.text : a == Act::Email ? email_ : a == Act::Password ? password_ : code_;
        const bool wrong = !open && bad_ && !note_.empty() && (blame_ == Act::None || blame_ == a);
        const float r = f.h * 0.5f, lit = open ? (calm ? 1.f : settle(std::min(1.f, static_cast<float>(last_ - focusAt_) / static_cast<float>(kFocus)))) : 0.f;
        if (lit > 0.f) g.border(Box{f.x - dp(4) * lit, f.y - dp(4) * lit, f.w + dp(8) * lit, f.h + dp(8) * lit}, r + dp(4) * lit, dp(4) * lit, faded(theme::kBlue, 0.22f * lit));
        g.rrect(f, r, theme::kDark);
        if (open) g.border(f, r, dp(1) + dp(1) * lit, faded(theme::kBlue, 0.5f + 0.5f * lit));
        else g.border(f, r, wrong ? dp(1.5f) : dp(1), wrong ? theme::kDanger : value.empty() ? faded(theme::kSoft, 0.3f) : faded(theme::kSoft, 0.55f));
        const float ix = f.x + dp(20), cy = f.y + f.h * 0.5f, tx = f.x + dp(50);
        const uint32_t mark = wrong ? theme::kDanger : open ? theme::kBlue : value.empty() ? theme::kSoft : theme::kInk;
        if (a == Act::Email) g.icon(kMail, Box{ix, cy - dp(9), dp(18), dp(18)}, dp(18), mark);
        else if (a == Act::Password) g.icon(kLock, Box{ix, cy - dp(9), dp(18), dp(18)}, dp(18), mark);
        else for (int i = 0; i < 3; ++i) g.circle(ix + dp(3) + dp(6) * static_cast<float>(i), cy, dp(2.2f), mark);
        const float right = f.x + f.w - dp(secret || open ? 52 : 18);
        const char* name = a == Act::Email ? tr("Email") : a == Act::Password ? tr("Senha") : tr("Código");
        const bool raised = open || !value.empty();
        if (raised) g.text(font_, name, tx, f.y + dp(18), dp(11), wrong ? theme::kDanger : open ? theme::kBlue : theme::kSoft);
        if (open) {
            g.clip(Box{tx - dp(4), f.y, right - tx + dp(4), f.h});
            field_.drawText(g, font_, Box{f.x, f.y + dp(9), f.w, f.h - dp(9)}, tx - std::max(0.f, font_.width(field_.seen().substr(0, field_.seenCaret()), dp(15)) - (right - tx - dp(8))), dp(15), density_, nullptr, true);
            g.unclip();
            if (!field_.text.empty() && !secret) g.icon(ui::path::kClose, typing::Field::clearBox(f, density_), dp(16), theme::kInk);
        } else {
            std::string s = value.empty() ? std::string(hintOf(a)) : value;
            if (secret && !value.empty() && !reveal_) { typing::Field m; m.secret = true; m.text = value; s = m.seen(); }
            const float size = fits(s, dp(15), right - tx);
            if (value.empty()) g.text(font_, s, tx, cy + size * 0.36f, size, theme::kSoft);
            else g.text(font_, s, tx, f.y + f.h - dp(12), size, theme::kStrong);
            if (a == Act::Email && !wrong && !pro::cleanEmail(value).empty()) check(g, f.x + f.w - dp(26), cy, dp(8));  // bem escrito
        }
        if (secret) g.icon(reveal_ ? kEyeOff : kEye, eyeBox(f), dp(20), pressed(Act::Reveal) ? theme::kAccent : open ? theme::kInk : theme::kSoft);
    }
    /** O botão de seguir destes ecrãs: uma pílula azul. Cinzento enquanto falta alguma coisa (tocar leva ao que falta); a esperar, encolhe até ser uma
     *  roda que gira; se deu, a roda fica com um visto que cresce; se não deu, volta a crescer e o campo errado treme. */
    void go(Painter& g, Box b, const std::string& s, Act a, bool work) const {
        const float m = calm ? (morph_ > 0.f ? 1.f : 0.f) : settle(morph_);
        const float w = b.w + (b.h - b.w) * m;
        b = Box{b.x + (b.w - w) * 0.5f, b.y, w, b.h};
        if (pressed(a) && m == 0.f) b = b.inset(dp(1.5f));
        const bool full = ready() || work || then_;
        g.rrect(b, b.h * 0.5f, pressed(a) ? theme::kActive : full ? theme::kBlue : theme::kCell);
        const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
        if (then_) {
            const float u = calm ? 1.f : std::min(1.f, static_cast<float>(last_ - doneAt_) / 220.f), v = u - 1.f, r = dp(11) * (1.f + 2.7f * v * v * v + 1.7f * v * v);
            ui::sign(g, ui::Sign::Check, Box{cx - r, cy - r, 2 * r, 2 * r}, r * 1.6f, theme::kWhite);
            return;
        }
        if (m > 0.35f) {  // a roda: um arco que gira, feito de pontos que se apagam
            const float rr = b.h * 0.26f, turn = static_cast<float>(last_ % 900) / 900.f * 6.2831853f;
            for (int i = 0; i < 14; ++i) {
                const float t = static_cast<float>(i) / 13.f, ang = turn + t * 4.4f;
                g.circle(cx + std::cos(ang) * rr, cy + std::sin(ang) * rr, dp(1.6f), faded(theme::kWhite, (0.15f + 0.85f * t) * std::min(1.f, (m - 0.35f) / 0.3f)));
            }
            return;
        }
        const uint32_t ink = faded(full ? theme::kWhite : theme::kSoft, 1.f - m / 0.35f);
        const float size = fits(s, dp(16), b.w - dp(32));
        g.text(font_, s, cx - font_.width(s, size) * 0.5f, cy + size * 0.36f, size, ink);
    }
    const char* titleOf() const {
        switch (stage_) {
            case Stage::Start: return tr("Conta");
            case Stage::Join: return tr("Criar conta");
            case Stage::Check: return tr("Confirma o teu email");
            case Stage::Forgot: return tr("Esqueceste-te da senha?");
            case Stage::Reset: return tr("Senha nova");
            default: return tr("Entrar");
        }
    }
    const char* goWord(bool work) const {
        switch (stage_) {
            case Stage::Join: return work ? tr("A criar a conta…") : tr("Criar conta");
            case Stage::Check: return work ? tr("A confirmar…") : tr("Confirmar");
            case Stage::Forgot: return work ? tr("A enviar…") : tr("Enviar email");
            case Stage::Reset: return work ? tr("A guardar…") : tr("Guardar a senha");
            default: return work ? tr("A entrar…") : tr("Entrar");
        }
    }
    static const char* linkWord(Act a) {
        switch (a) {
            case Act::Forgot: return tr("Esqueci-me da senha");
            case Act::Join: return tr("Criar conta");
            case Act::Login: return tr("Já tenho conta: entrar");
            case Act::Leave: return tr("Voltar a entrar");  // o mesmo que Login, nos ecrãs da senha
            case Act::Confirmed: return tr("Já confirmei: entrar");
            case Act::Again: return tr("Enviar outra vez");
            case Act::Other: return tr("Mudar de email");
            default: return "";
        }
    }
    /** Entrar, criar conta, confirmar o email, esqueci-me da senha e a senha nova: o mesmo ecrã, com outros campos. */
    void drawSign(Painter& g) const {
        const Box b = form();
        const bool work = busy();
        g.text(font_, titleOf(), dp(54), dp(34), dp(20), theme::kStrong);
        if (stage_ == Stage::Start) { drawStart(g); return; }
        const std::string to = account && !account->asked().empty() ? account->asked() : email_;
        if (about()) {
            std::string line;
            if (stage_ == Stage::Forgot) line = tr("Enviamos um email para escolheres uma senha nova");
            else if (stage_ == Stage::Reset && recovering()) line = lang::with(tr("Escolhe a senha nova da conta %"), {account->email()});
            else line = lang::with(tr("Enviámos um email para %"), {to});
            const bool mail = stage_ != Stage::Forgot && !(stage_ == Stage::Reset && recovering());
            if (mail) g.icon(kMail, Box{b.x, b.y + dp(1), dp(16), dp(16)}, dp(16), theme::kSoft);
            g.text(font_, line, b.x + (mail ? dp(22) : 0.f), b.y + dp(14), fits(line, dp(13), b.w - (mail ? dp(22) : 0.f)), theme::kSoft);
        }
        if (typing_) {  // a escrever: só o campo, em cima, onde o teclado não chega
            field(g, moved(slot(0), nudge()), which_);
            return;
        }
        if (const char* h = heading()) {
            const float size = fits(h, dp(22), b.w), k = rise(0);
            g.text(font_, h, b.x + (b.w - font_.width(h, size)) * 0.5f, top() + dp(26) + dp(12) * (1.f - k), size, faded(theme::kStrong, k));
        }
        const std::vector<Act> f = fields();
        for (size_t i = 0; i < f.size(); ++i) {
            const bool blamed = bad_ && !note_.empty() && (blame_ == Act::None || blame_ == f[i]);
            field(g, moved(arriving(slot(static_cast<int>(i)), static_cast<int>(i)), blamed ? nudge() : 0.f), f[i]);
        }
        const int after = static_cast<int>(f.size());
        if (stage_ == Stage::Check) {
            const Box p = arriving(pasteBox(), after);
            g.rrect(pressed(Act::Paste) ? p.inset(dp(1.5f)) : p, p.h * 0.5f, pressed(Act::Paste) ? theme::kActive : theme::kCell);
            middle(g, tr("Colar"), p, dp(15), theme::kStrong);
        }
        go(g, arriving(goBox(), after), goWord(false), stage_ == Stage::Check || stage_ == Stage::Reset ? Act::Enter : Act::Send, work);
        for (int i = 0; i < links(); ++i) {
            const Act a = linkOf(i);
            link(g, arriving(linkBox(i), after + 1), linkWord(a == Act::Login && (stage_ == Stage::Forgot || stage_ == Stage::Reset) ? Act::Leave : a), a);
        }
        std::string note = note_;
        if (note.empty() || (about() && note_.find('@') != std::string::npos && note_ == lang::with(tr("Enviámos um email para %"), {to}))) {
            note = stage_ == Stage::Check ? tr("Abre o link do email ou escreve o código. Vê também a pasta de spam.")
                 : stage_ == Stage::Reset && !recovering() ? tr("Escreve o código do email e a senha nova.")
                 : std::string();
            if (!note.empty()) { story(g, note, b.x, noteY(), dp(12.5f), b.w, theme::kSoft, true); return; }
        }
        if (!note.empty()) story(g, note, b.x, noteY(), dp(12.5f), b.w, bad_ ? theme::kDanger : theme::kSoft, true);
    }
    /** A primeira escolha: entrar com o Google, com o email, ou criar uma conta. Tudo ao meio, em pílulas, a entrar uma a uma. */
    void drawStart(Painter& g) const {
        const Box f = form();
        const std::string head = tr("Entra na tua conta");
        {
            const float size = fits(head, dp(24), f.w), k = rise(0);
            g.text(font_, head, f.x + (f.w - font_.width(head, size)) * 0.5f, top() + dp(30) + dp(12) * (1.f - k), size, faded(theme::kStrong, k));
        }
        const auto pill = [&](Box k, Act a, uint32_t fill, uint32_t down) {
            if (pressed(a)) k = k.inset(dp(1.5f));
            g.rrect(k, k.h * 0.5f, pressed(a) ? down : fill);
            return k;
        };
        if (outside) {  // o botão do Google é branco, com a marca dele, como em todo o lado
            // o tema claro das regras do Google: fundo branco, contorno #747775 de 1 dp, letra #1F1F1F; o G com 10 dp até ao texto
            const Box k = pill(arriving(googleBox(), 1), Act::Google, theme::kWhite, 0xFFE8EAEDu);
            g.border(k, k.h * 0.5f, dp(1), 0xFF747775u);
            const std::string s = busy() ? tr("Um momento…") : tr("Continuar com o Google");
            const float logo = dp(20), size = fits(s, dp(15.5f), k.w - dp(24) - logo - dp(10)), wide = logo + dp(10) + font_.width(s, size), x = k.x + (k.w - wide) * 0.5f, cy = k.y + k.h * 0.5f;
            gee(g, x + logo * 0.5f, cy, logo);
            g.text(font_, s, x + logo + dp(10), cy + size * 0.36f, size, 0xFF1F1F1Fu);
        }
        {
            const Box k = pill(arriving(mailBox(), 2), Act::Mail, theme::kCell, theme::kActive);
            const std::string s = tr("Continuar com o email");
            const float size = fits(s, dp(15.5f), k.w - dp(70)), wide = font_.width(s, size) + dp(32), x = k.x + (k.w - wide) * 0.5f, cy = k.y + k.h * 0.5f;
            g.icon(kMail, Box{x, cy - dp(10), dp(20), dp(20)}, dp(20), theme::kStrong);
            g.text(font_, s, x + dp(32), cy + size * 0.36f, size, theme::kStrong);
        }
        {
            const Box k = arriving(joinBox(), 3);
            if (pressed(Act::Join)) g.rrect(k, k.h * 0.5f, theme::kPress);
            const std::string a = tr("Ainda não tens conta?"), c = tr("Criar conta");
            const float size = fits(a + " " + c, dp(13.5f), k.w - dp(12)), wa = font_.width(a + " ", size), x = k.x + (k.w - wa - font_.width(c, size)) * 0.5f, y = k.y + k.h * 0.5f + size * 0.36f;
            g.text(font_, a + " ", x, y, size, theme::kSoft);
            g.text(font_, c, x + wa, y, size, theme::kBlue);
        }
        if (!note_.empty()) story(g, note_, f.x, noteY(), dp(12.5f), f.w, bad_ ? theme::kDanger : theme::kSoft, true);
    }
    void gee(Painter& g, float x, float y, float size) const { ui::googleMark(g, x, y, size); }
    /** Quem tem o Pro (pedido do dono em 02/01/2027: "refaz" e "deixa mais vivo"). À esquerda as gravações, como na montra. À direita: o visto, que
     *  chega com uma onda e riscos de cor quando o Pro acabou de ficar ativo e depois respira devagar; o plano tal como o servidor o diz (sem datas
     *  inventadas: só a do fim de um mensal cancelado); e os botões, que afundam ao toque. Tudo entra em mola, um de cada vez. */
    void drawMine(Painter& g) const {
        g.text(font_, "Animation Studio Pro", dp(54), dp(34), dp(20), theme::kStrong);
        drawShow(g);
        const Box b = mine();
        const float cx = b.x + b.w * 0.5f, since = static_cast<float>(last_ - popAt_);
        const float pop = spring(since, 0.55f, 0.42f);
        const Box seal = arrivingOffer(Box{cx - dp(30), b.y + dp(6), dp(60), dp(60)}, 0);
        const float sy = seal.y + seal.h * 0.5f;
        if (!calm) {  // em repouso: duas ondas leves que saem do visto, uma atrás da outra
            for (int k = 0; k < 2; ++k) {
                const float u = static_cast<float>((last_ + 1400 * k) % 2800) / 2800.f;
                const float r = dp(30) + dp(26) * u, a = 0.16f * (1.f - u) * (1.f - u);
                ring(g, cx, sy, r, dp(2), faded(theme::kBlue, a));
            }
        }
        if (!calm && since < static_cast<float>(kBurst)) {  // acabou de ficar ativo: uma onda grande e riscos de cor que saltam do visto
            static constexpr uint32_t c[5] = {0xFFFF8A4Cu, 0xFFFFCB57u, 0xFF3FD6A2u, 0xFFF2709Cu, 0xFF58B7F6u};
            const float u = since / static_cast<float>(kBurst), out = 1.f - (1.f - u) * (1.f - u) * (1.f - u);
            ring(g, cx, sy, dp(30) + dp(70) * out, dp(3) * (1.f - u), faded(theme::kBlue, 0.5f * (1.f - u)));
            for (int i = 0; i < 20; ++i) {
                const float a = static_cast<float>(i) * 0.3141593f + 0.1f, far = dp(i % 2 ? 80 : 58), r0 = dp(32) + far * out, r1 = r0 + dp(13) * (1.f - u);
                g.capsule(cx + std::cos(a) * r0, sy + std::sin(a) * r0, cx + std::cos(a) * r1, sy + std::sin(a) * r1, dp(5) * (1.f - u), c[i % 5]);
            }
        }
        const float breath = calm ? 0.f : std::sin(static_cast<float>(last_ % 3000) / 3000.f * 6.2831853f);
        g.circle(cx, sy, dp(34), faded(theme::kBlue, 0.14f + 0.05f * breath));  // o halo
        check(g, cx, sy, dp(27) * std::max(0.05f, calm ? 1.f : since < 2500.f ? pop : 1.f + 0.015f * breath));
        const Box title = arrivingOffer(Box{b.x, seal.y + dp(70), b.w, dp(30)}, 1);
        middle(g, tr("Tens o Pro"), title, dp(24), theme::kStrong);
        const Box under = arrivingOffer(Box{b.x, title.y + dp(30), b.w, dp(20)}, 2);
        middle(g, !note_.empty() ? note_ : tr("Todas as ferramentas do Pro estão abertas"), under, dp(12.5f), bad_ && !note_.empty() ? theme::kDanger : theme::kSoft);
        {  // o plano, como o servidor o diz
            const Box c = arrivingOffer(pushed(planCard(), Act::Handle), 3);
            g.rrect(c, dp(theme::kPanel), pressed(Act::Handle) ? theme::kActive : theme::kCell);
            const std::string kind = account ? account->kind() : std::string();
            const std::string name = kind == "vitalicio" ? tr("Para sempre") : kind == "anual" ? tr("Anual") : tr("Mensal");
            std::string how = kind == "vitalicio" ? tr("Pago uma vez") : kind == "anual" ? tr("Renova todos os anos") : tr("Renova todos os meses");
            bool ending = false;
            if (account && account->ends() > 0 && kind != "vitalicio") {  // cancelado: fica até ao fim do que já se pagou
                char d[40];
                const std::time_t e = static_cast<std::time_t>(account->ends());
                std::tm t{};
                gmtime_r(&e, &t);
                std::snprintf(d, sizeof d, "%02d/%02d/%04d", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
                how = lang::with(tr("Cancelado: fica até %"), {d});
                ending = true;
            }
            const float x = c.x + dp(18), half = c.w * 0.5f - (browser ? dp(14) : 0.f);
            if (browser) g.icon(kMore, Box{c.x + c.w - dp(34), c.y, dp(24), c.h}, dp(22), theme::kSoft);  // toca-se para gerir
            g.text(font_, tr("O teu plano"), x, c.y + dp(22), dp(11.5f), theme::kSoft);
            g.text(font_, name, x, c.y + dp(44), fits(name, dp(17), half - dp(18)), theme::kStrong);
            const float end = c.x + c.w - dp(browser ? 40 : 18), hw = fits(how, dp(12.5f), half - dp(18));
            g.text(font_, how, end - font_.width(how, hw), c.y + dp(44), hw, ending ? theme::kDanger : theme::kBlue);
            if (account && !account->email().empty()) {
                const float ew = fits(account->email(), dp(11.5f), half - dp(18));
                g.text(font_, account->email(), end - font_.width(account->email(), ew), c.y + dp(22), ew, theme::kSoft);
            }
        }
        liveKey(g, arrivingOffer(doneBox(), 4), Act::Done, bought_ ? tr("Começar a criar") : tr("Voltar aos projetos"));
        if (managing_ || busy()) drawHandle(g);
    }
    /** "Gerir plano": um painel ao meio, com os recibos e o cancelar em linhas separadas. Os dois fazem-se na página segura da loja. */
    int handleRows() const {
        const std::string kind = account ? account->kind() : std::string();
        return kind == "vitalicio" || (account && account->ends() > 0) ? 1 : 2;  // o vitalício não renova; um mensal já cancelado não se cancela outra vez
    }
    Box handleBox() const {
        const float w = std::min(dp(420), w_ - dp(48)), h = dp(150) + dp(70) * static_cast<float>(handleRows());
        return Box{std::round((w_ - w) * 0.5f), std::round((h_ - h) * 0.5f), w, h};
    }
    Box closeBox() const { const Box p = handleBox(); return Box{p.x + p.w - dp(52), p.y + dp(8), dp(44), dp(44)}; }
    Box handleRow(int i) const { const Box p = handleBox(); return Box{p.x + dp(16), p.y + dp(96) + dp(70) * static_cast<float>(i), p.w - dp(32), dp(60)}; }
    void drawHandle(Painter& g) const {
        const float in = calm ? 1.f : std::min(1.f, static_cast<float>(last_ - manageAt_) / 180.f);
        g.rrect(Box{0, 0, w_, h_}, 0, static_cast<uint32_t>(0xA0 * in) << 24);
        const float k = spring(static_cast<float>(last_ - manageAt_), 0.42f, 0.62f);
        Box p = handleBox();
        p.y += dp(40) * (1.f - k);
        const float dy = p.y - handleBox().y;
        g.rrect(p, dp(theme::kPanel), theme::kBar);
        g.text(font_, tr("Gerir plano"), p.x + dp(24), p.y + dp(40), dp(20), theme::kStrong);
        const Box x = closeBox();
        if (pressed(Act::Close)) g.circle(x.x + x.w * 0.5f, x.y + x.h * 0.5f + dy, dp(18), theme::kPress);
        g.icon(ui::path::kClose, Box{x.x, x.y + dy, x.w, x.h}, dp(20), theme::kInk);
        const std::string kind = account ? account->kind() : std::string();
        const std::string line = kind == "vitalicio" ? tr("Pro para sempre") : kind == "anual" ? tr("Pro anual") : tr("Pro mensal");
        g.text(font_, line + (account && !account->email().empty() ? ", " + account->email() : std::string()), p.x + dp(24), p.y + dp(64), fits(line + ", " + (account ? account->email() : std::string()), dp(12.5f), p.w - dp(48)), theme::kSoft);
        for (int i = 0; i < handleRows(); ++i) {
            Box r = pushed(handleRow(i), Act::Manage, i);
            r.y += dy + dp(14) * (1.f - spring(static_cast<float>(last_ - manageAt_) - 60.f * static_cast<float>(i + 1), 0.45f, 0.6f));
            g.rrect(r, dp(theme::kKey) + dp(4), pressed(Act::Manage, i) ? theme::kActive : theme::kCell);
            const bool stop = i == 1;
            const float cy = r.y + r.h * 0.5f;
            g.circle(r.x + dp(30), cy, dp(17), faded(stop ? theme::kDanger : theme::kBlue, 0.16f));
            g.icon(stop ? kStop : kReceipt, Box{r.x + dp(18), cy - dp(12), dp(24), dp(24)}, dp(18), stop ? theme::kDanger : theme::kBlue);
            const std::string head = stop ? tr("Cancelar a renovação") : tr("Recibos e faturas");
            const std::string note = stop ? tr("O Pro fica até ao fim do que já pagaste") : tr("Vê e descarrega o que pagaste");
            const float tx = r.x + dp(60), room = r.w - dp(60) - dp(36);
            g.text(font_, head, tx, cy - dp(3), fits(head, dp(15), room), stop ? theme::kDanger : theme::kStrong);
            g.text(font_, busy() && down_ == Hit{Act::Manage, i} ? tr("Um momento…") : note, tx, cy + dp(15), fits(note, dp(11.5f), room), theme::kSoft);
            g.icon(kMore, Box{r.x + r.w - dp(34), r.y, dp(24), r.h}, dp(20), theme::kSoft);
        }
        const std::string foot = busy() ? tr("A abrir a página segura da loja…") : tr("Abre na página segura da loja");
        middle(g, foot, Box{p.x, p.y + p.h - dp(38), p.w, dp(24)}, dp(11.5f), theme::kSoft);
    }
    static constexpr const char* kMore = "M10 6L8.59 7.41 13.17 12l-4.58 4.59L10 18l6-6z";
    static constexpr const char* kReceipt = "M18 17H6v-2h12v2zm0-4H6v-2h12v2zm0-4H6V7h12v2zM3 22l1.5-1.5L6 22l1.5-1.5L9 22l1.5-1.5L12 22l1.5-1.5L15 22l1.5-1.5L18 22l1.5-1.5L21 22V2l-1.5 1.5L18 2l-1.5 1.5L15 2l-1.5 1.5L12 2l-1.5 1.5L9 2 7.5 3.5 6 2 4.5 3.5 3 2v20z";
    static constexpr const char* kStop = "M12 2C6.47 2 2 6.47 2 12s4.47 10 10 10 10-4.47 10-10S17.53 2 12 2zm5 13.59L15.59 17 12 13.41 8.41 17 7 15.59 10.59 12 7 8.41 8.41 7 12 10.59 15.59 7 17 8.41 13.41 12 17 15.59z";
    void ring(Painter& g, float x, float y, float r, float width, uint32_t argb) const {
        if (width < 0.3f || (argb >> 24) == 0) return;
        g.border(Box{x - r, y - r, 2 * r, 2 * r}, r, width, argb);
    }
    /** A sombra dos botões principais do Pro: esbatida até nada (sem a pílula de borda dura que parecia um segundo botão), mais leve e mais
     *  perto quando o botão afunda ao toque, e a respirar devagar com o halo. */
    void keyShadow(Painter& g, const Box& b, Act a, float breath) const {
        const bool down = pressed(a);
        const float dy = dp(down ? 2.f : 6.f), blur = dp(down ? 10.f : 20.f), alpha = (down ? 0.16f : 0.26f) + 0.06f * breath;
        g.softShadow(b, b.h * 0.5f, dy, blur, faded(theme::kBlue, alpha));
    }
    /** Um botão principal vivo: o halo respira por baixo, uma luz suave atravessa-o, e afunda ao toque. */
    void liveKey(Painter& g, Box b, Act a, const std::string& word) const {
        b = pushed(b, a);
        const float r = b.h * 0.5f, breath = calm ? 0.5f : 0.5f + 0.5f * std::sin(static_cast<float>(last_ % 2600) / 2600.f * 6.2831853f);
        keyShadow(g, b, a, breath);
        g.rrect(b, r, pressed(a) ? theme::kActive : theme::kBlue);
        if (!calm) glow(g, b);
        middle(g, word, b, fits(word, dp(16), b.w - dp(32)), theme::kWhite);
    }
    /** A luz que atravessa um botão em 3,2 s: tiras finas, cada uma com a sua força (uma curva em sino), para não se verem degraus. */
    void glow(Painter& g, const Box& b) const {
        const float u = static_cast<float>(last_ % 3200) / 3200.f, x = b.x - b.w * 0.5f + b.w * 2.f * u, w = b.w * 0.42f;
        constexpr int kStrips = 48;
        g.clip(b);
        for (int k = 0; k < kStrips; ++k) {
            const float u0 = static_cast<float>(k) / kStrips, d = (u0 + 0.5f / kStrips - 0.5f) / 0.2f, a = 44.f * std::exp(-d * d);
            if (a < 1.f) continue;
            const float x0 = std::max(b.x, x - w * 0.5f + w * u0), x1 = std::min(b.x + b.w, x - w * 0.5f + w * (u0 + 1.f / kStrips));  // tiras encostadas, sem sobrepor
            if (x1 <= x0) continue;
            // só dentro da pílula: nas pontas redondas cada lado da tira segue o arco, para a luz nunca passar do botão
            const float r = b.h * 0.5f, cy = b.y + r;
            const auto half = [&](float at) { const float past = std::max(0.f, std::max(b.x + r - at, at - (b.x + b.w - r))); return past >= r ? 0.f : std::sqrt(r * r - past * past); };
            const float h0 = half(x0), h1 = half(x1);
            if (h0 <= 0.f && h1 <= 0.f) continue;
            g.fresh({4, x0, cy + h0, x0, cy - h0, x1, cy - h1, x1, cy + h1}, static_cast<uint32_t>(a) << 24 | 0xFFFFFFu);
        }
        g.unclip();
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
        const float pw = std::min(w_ - dp(48), dp(300)), ph = std::min(pw * 0.5f, web.h * 0.5f);
        show_.alone(g, font_, Box{(w_ - pw) * 0.5f, mid - dp(36) - ph, pw, ph}, dp(14));
        middle(g, pay ? tr("A abrir o pagamento…") : tr("A abrir as tuas compras…"), Box{dp(24), mid - dp(20), w_ - dp(48), dp(28)}, dp(16), theme::kStrong);
        if (pay) middle(g, std::string(tr(kPlans[plan_].name)) + ": " + total(plan_), Box{dp(24), mid + dp(8), w_ - dp(48), dp(22)}, dp(13), theme::kSoft);
    }

    const float& density_;
    const font::Font& font_;
    float w_ = 0, h_ = 0;
    Stage stage_ = Stage::Login;
    int plan_ = 0, was_ = 0, step_ = 0, ptr_ = -1;
    Hit let_;               // o último botão largado, para ele voltar a saltar
    int64_t letAt_ = -100000;
    std::string email_, password_, code_, note_;  // a senha só vive aqui, enquanto se escreve e se manda
    bool bad_ = false, typing_ = false, bought_ = false, asked_ = false, buying_ = false, reveal_ = false;
    Act which_ = Act::Email;  // o campo onde se está a escrever
    Act blame_ = Act::None;   // o campo que o aviso diz estar mal
    typing::Field field_;
    Browser::View view_;
    Hit down_;
    mutable showcase::Showcase show_;  // as gravações leem-se ao desenhar
    bool managing_ = false;  // "Gerir plano" aberto
    int64_t manageAt_ = -100000;
    int64_t last_ = 0, popAt_ = -100000, sureAt_ = 0, enterAt_ = -100000, planAt_ = -100000, shakeAt_ = -100000, drawnAt_ = 0, holdAt_ = -100000, doneAt_ = 0;
    std::function<void()> then_;  // o ecrã seguinte, depois do visto no botão
    int from_ = 1;                // de que lado entram as peças do ecrã novo
    bool forAccount_ = false;     // veio da Conta, nas Definições: ao entrar volta lá
    bool accountDone_ = false;
    int64_t focusAt_ = -100000;   // quando se abriu o campo onde se escreve
    float morph_ = 0;             // o botão de seguir: 0 = inteiro, 1 = uma roda a girar
    static constexpr float kFieldH = 52, kRow = 62, kStartH = 58 + 2 * 62 + 36;
};

}  // namespace studio::counter
