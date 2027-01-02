// As definições da aplicação, abertas na lista dos projetos, por grupos numa coluna à esquerda (pedido do dono em 01/01/2027):
// - Conta: entrar ou criar conta (os ecrãs são os do studio_counter.hpp), quem entrou, o plano, terminar a sessão e, à parte, apagar a conta;
// - Interface: a arrumação (com pré-visualização, onde se arrastam os botões, a timeline e as ferramentas), a transparência e as cores;
// - Língua;
// - Nuvem e cópias: o painel da nuvem (studio_cloudpane.hpp), que tem os toques e o desenho dele; daqui só recebe o sítio.
// A interface e a língua veem-se logo, mas só ficam quando se confirma; sair é cancelar. A conta muda logo, porque fala com o servidor.
#pragma once
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "studio_account.hpp"
#include "studio_avatar.hpp"
#include "studio_cloudpane.hpp"
#include "studio_photo.hpp"
#include "studio_glyphs.hpp"
#include "studio_lang.hpp"
#include "studio_organize.hpp"
#include "studio_tones.hpp"

namespace studio::settings {

using ui::Box;
using ui::Painter;
using ui::Sign;
namespace theme = ui::theme;

/** O que aqui se escolhe. */
struct Choice {
    organize::Look look;
    tones::Tone tone;
    int tongue = lang::kAuto;  // a língua
    bool operator==(const Choice& o) const { return look == o.look && tone == o.tone && tongue == o.tongue; }
};

enum class Btn : int { None, Board, Side, Opacity, Tone, Hue, Accent, AccentHue, Reset, Done, Back, Speak, Part, Google, Mail, Join, Pro, SignOut, Erase, Sure, Keep, Name, Face, Gallery, Unface, Shut, UseFace, Leave, Bring };
/** Open: fica; Kept: confirmou; Left: saiu sem guardar; Asked: pede à app o que want() diz (entrar, criar conta, ver o Pro). */
enum class End : int { Open, Kept, Left, Asked };
/** Os grupos da coluna da esquerda, por esta ordem. */
enum class Part : int { Account, Interface, Tongue, Cloud, kParts };
/** O que a Conta pede à app. */
enum class Want : int { None, Google, Mail, Join, Pro, Name, Photo };

class Settings {
public:
    static constexpr int64_t kHoldMs = 420;

    Settings(const float& density, const font::Font& f) : cloud(density, f), density_(density), font_(f) {}
    pro::Account* account = nullptr;  // nulo: sem contas (a Conta diz só isso)
    bool google = true;               // há como entrar com o Google

    cloud::Pane cloud;  // a Nuvem e cópias

    Part part() const { return part_; }
    void show(Part p) { part_ = p; sure_ = leaving_ = false; faceMenu_ = false; crop_.stop(); shownAt_ = last_; if (p == Part::Cloud) cloud.open(); }
    bool calm = false;  // o Android pede para reduzir as animações: tudo aparece já no sítio
    /** A imagem que se escolheu na galeria para a foto do perfil: abre o recorte em círculo. */
    void crop(png::Image img) { faceMenu_ = false; if (img.w > 0 && img.h > 0) crop_.start(std::move(img)); }
    bool cropping() const { return crop_.on(); }
    /** Para os testes e a gravação: o recorte aberto. */
    avatar::Cropper& cropper() { return crop_; }
    /** O que a Conta pediu; lê-se uma vez. */
    Want takeWant() { return std::exchange(want_, Want::None); }
    void layout(int w, int h) { w_ = static_cast<float>(w); h_ = static_cast<float>(h); cloud.layout(cloudBox()); }

    void open(const Choice& now) {
        was_ = now;
        tone_ = now.tone;
        lang::state().chosen = now.tongue;
        board_.open(now.look);
        ptr_ = -1; down_ = Zone{}; tried_ = false; told_.clear(); sure_ = leaving_ = false;
        cloud.account = account;
        cloud.open();
        tones::wear(tone_);
    }
    /** Sai sem guardar: volta a cor que estava. */
    void leave() { tones::wear(was_.tone); lang::state().chosen = was_.tongue; ptr_ = -1; sure_ = leaving_ = false; faceMenu_ = false; crop_.stop(); }
    Choice choice() const { return Choice{board_.look, tone_, lang::state().chosen}; }
    const organize::Board& board() const { return board_; }
    /** O nome do desenho que se está a segurar; lê-se uma vez. */
    std::string takeTold() { return std::exchange(told_, std::string()); }
    bool waiting() const { return (part_ == Part::Cloud && cloud.waiting()) || (ptr_ >= 0 && (down_.b == Btn::Side || down_.b == Btn::Sure)) || erasing_ || (account && account->busy()); }

    bool tick(int64_t t) {
        const float dt = static_cast<float>(std::max<int64_t>(0, std::min<int64_t>(50, t - last_)));
        last_ = t;
        if (ptr_ >= 0 && down_.b == Btn::Side && !held_ && t - downT_ >= kHoldMs) {
            static constexpr const char* kSides[4] = {"Timeline em cima", "Timeline em baixo", "Ferramentas à esquerda", "Ferramentas à direita"};
            held_ = true;
            told_ = tr(kSides[down_.i]);
            return true;
        }
        if (ptr_ >= 0 && down_.b == Btn::Sure && !held_ && t - downT_ >= kEraseMs) {  // segurou até encher: apaga
            held_ = true; sure_ = false; erasing_ = true;
        }
        if (erasing_ && account && !account->busy()) { erasing_ = false; account->erase(); return true; }  // espera que a conta acabe o que estava a fazer
        if (ptr_ >= 0 && down_.b == Btn::Sure) return true;
        if (part_ == Part::Cloud) {
            const bool again = cloud.tick(t);
            if (std::string s = cloud.takeTold(); !s.empty()) told_ = std::move(s);
            return again;
        }
        const bool rising = !calm && part_ == Part::Account && t - shownAt_ < 1800;  // os blocos da Conta a entrar
        return moving_ = board_.tick(dt) || rising;
    }
    bool moving() const { return part_ == Part::Cloud ? cloud.moving() : moving_; }
    /** O botão de voltar: true = fechou alguma coisa cá dentro, e fica-se. */
    bool back() { return part_ == Part::Cloud && cloud.back(); }

    /** Um toque; diz como ficou. [action]: 0 desce, 1 move, 2 sobe, 3 cancela. */
    End touch(int action, int id, float x, float y, int64_t t) {
        if (crop_.on()) {
            if (action == 0 && ptr_ < 0) for (const Zone& z : zones()) if (z.box.has(x, y) && z.b != Btn::None) { ptr_ = id; down_ = z; return End::Open; }
            if (id == ptr_ && down_.b != Btn::None) {
                if (action < 2) return End::Open;
                const Zone d = down_;
                ptr_ = -1; down_ = Zone{};
                if (action == 2 && d.box.has(x, y)) {
                    if (d.b == Btn::Shut) crop_.stop();
                    else if (d.b == Btn::UseFace && account && !account->busy()) {
                        const std::string jpeg = crop_.jpeg();
                        if (!jpeg.empty() && account->setFace(jpeg)) { crop_.stop(); told_ = tr("A guardar a foto…"); }
                        else told_ = tr("Não foi possível guardar a foto");
                    }
                }
                return End::Open;
            }
            crop_.touch(action, id, x, y, cropBox(), density_);
            return End::Open;
        }
        if (action == 0) {
            if (ptr_ >= 0) return End::Open;
            ptr_ = id; downT_ = t; held_ = false; x0_ = x; y0_ = y;
            down_ = Zone{};
            for (const Zone& z : zones()) if (z.box.has(x, y)) down_ = z;
            place();
            if (down_.b == Btn::Board) { board_.down(x, y); tried_ = tried_ || board_.holding(); }
            if (ours()) cloud.touch(0, id, x, y, t);
            slide(x);
            return End::Open;
        }
        if (id != ptr_ && action != 3) return End::Open;
        if (ours()) {  // o toque começou no painel da nuvem: é dele até levantar
            cloud.touch(action, id, x, y, t);
            if (action == 1) return End::Open;
            ptr_ = -1; down_ = Zone{};
            const cloud::Pane::Want w = cloud.take();
            if (w == cloud::Pane::Want::Account) show(Part::Account);
            if (w == cloud::Pane::Want::Pro) { want_ = Want::Pro; return End::Asked; }
            return End::Open;
        }
        if (action == 1) {
            if (down_.b == Btn::Board && (dragged_ || std::hypot(x - x0_, y - y0_) > dp(6))) { dragged_ = moving_ = true; board_.drag(x, y); }
            slide(x);
            return End::Open;
        }
        const Zone d = down_;
        const bool same = action == 2 && !held_ && d.box.has(x, y);
        if (d.b == Btn::Board) { board_.up(action == 2 && dragged_); moving_ = true; }
        ptr_ = -1; down_ = Zone{}; dragged_ = false;
        if (!same) return End::Open;
        if ((sure_ || leaving_) && d.b != Btn::Sure && d.b != Btn::Keep && d.b != Btn::Leave && d.b != Btn::Bring) return End::Open;  // com a pergunta aberta só ela responde
        if (faceMenu_) {  // a foto: escolher outra, tirá-la, ou nada
            faceMenu_ = false;
            if (d.b == Btn::Gallery) { want_ = Want::Photo; return End::Asked; }
            if (d.b == Btn::Unface && account && !account->busy()) { account->dropFace(); told_ = tr("A tirar a foto…"); }
            return End::Open;
        }
        if (d.b == Btn::Part) {
            show(static_cast<Part>(d.i));
            shownAt_ = t;
        } else if (d.b == Btn::Speak) {
            lang::state().chosen = d.i - 1;
        } else if (d.b == Btn::Google || d.b == Btn::Mail || d.b == Btn::Join || d.b == Btn::Pro || d.b == Btn::Name) {
            want_ = d.b == Btn::Google ? Want::Google : d.b == Btn::Mail ? Want::Mail : d.b == Btn::Join ? Want::Join : d.b == Btn::Name ? Want::Name : Want::Pro;
            return End::Asked;
        } else if (d.b == Btn::Face) {
            if (account && account->hasFace()) faceMenu_ = true;
            else { want_ = Want::Photo; return End::Asked; }  // sem foto, vai logo à galeria
        } else if (d.b == Btn::SignOut) {
            if (account && !account->busy()) { if (unsynced().any()) leaving_ = true; else account->signOut(); }  // com coisas só de um lado da nuvem, pergunta-se antes
        } else if (d.b == Btn::Leave) {
            leaving_ = false;
            if (account && !account->busy()) account->signOut();
        } else if (d.b == Btn::Bring) {
            if (cloud.ferry) { cloud.ferry->bringAll(); told_ = tr("A trazer tudo da nuvem…"); }
            leaving_ = sure_ = false;
        } else if (d.b == Btn::Erase) {
            sure_ = true;
        } else if (d.b == Btn::Keep) {
            sure_ = leaving_ = false;
        } else if (d.b == Btn::Sure) {
            told_ = tr("Segura o botão até encher para apagar a conta");
        } else if (d.b == Btn::Side) {
            organize::Look l = board_.look;
            if (d.i < 2) l.bottom = d.i == 1; else l.right = d.i == 3;
            board_.change(l);
            moving_ = true;
        } else if (d.b == Btn::Tone) {
            tone_.which = d.i;
            tone_.day = tone_.is().day;  // a cor própria continua clara ou escura, como o tema de onde se vem
            tones::wear(tone_);
        } else if (d.b == Btn::Accent) {
            tone_.act = d.i ? tones::kAccents[d.i - 1].hue : -1;
            tones::wear(tone_);
        } else if (d.b == Btn::Reset) {
            board_.change(organize::Look{});
            tones::wear(tone_ = tones::Tone{});
            lang::state().chosen = lang::kAuto;
            moving_ = true;
        } else if (d.b == Btn::Done) {
            was_ = choice();
            return End::Kept;
        } else if (d.b == Btn::Back) {
            return End::Left;
        }
        return End::Open;
    }

    void draw(Painter& g) {
        g.rrect(Box{0, 0, w_, h_}, 0, theme::kBack);
        g.icon("M20 11H7.83l5.59-5.59L12 4l-8 8 8 8 1.41-1.41L7.83 13H20v-2z", backBox(), dp(20), down_.b == Btn::Back ? theme::kAccent : theme::kInk);
        g.text(font_, tr("Definições"), dp(54), dp(33), dp(18), theme::kStrong);
        if (staged()) {  // a interface e a língua só ficam quando se confirma
            if (part_ == Part::Interface || part_ == Part::Tongue) key(g, resetBox(), tr("Repor"), Sign::Reset, Btn::Reset, theme::kCell);
            key(g, doneBox(), tr("Confirmar"), Sign::Check, Btn::Done, theme::kBlue);
        }
        for (int i = 0; i < static_cast<int>(Part::kParts); ++i) {
            const Box r = partBox(i);
            const bool on = static_cast<int>(part_) == i, down = down_.b == Btn::Part && down_.i == i;
            if (on || down) g.rrect(r, r.h * 0.5f, on ? theme::kCell : theme::kPress);
            g.icon(kPartIcon[i], Box{r.x + dp(12), r.y, dp(20), r.h}, dp(20), on ? theme::kBlue : theme::kSoft);
            g.text(font_, tr(kPartName[i]), r.x + dp(42), r.y + r.h * 0.5f + dp(theme::kText) * 0.36f, dp(theme::kText), on ? theme::kStrong : theme::kInk);
        }
        switch (part_) {
            case Part::Account: drawAccount(g); break;
            case Part::Interface: drawInterface(g); break;
            case Part::Tongue: drawTongue(g); break;
            default: drawCloud(g); break;
        }
        if (sure_ || leaving_) drawSure(g);
        if (faceMenu_) drawFaceMenu(g);
        if (crop_.on()) drawCrop(g);
    }
    /** A foto da conta numa roda; false se não há (ou não abre). Refaz-se só quando muda. */
    bool drawFace(Painter& g, const Box& b) const {
        if (!account || !account->hasFace()) return false;
        const int side = std::max(8, static_cast<int>(std::lround(b.w)));
        if (faceSerial_ != account->faceSerial() || faceSide_ != side) {
            faceSerial_ = account->faceSerial(); faceSide_ = side; facePx_.clear();
            png::Image img;
            const std::string& f = account->face();
            if (photo::open(reinterpret_cast<const uint8_t*>(f.data()), f.size(), &img) && img.w > 0 && img.h > 0) {
                const float s = static_cast<float>(std::min(img.w, img.h));
                facePx_ = avatar::square(img, (img.w - s) * 0.5f, (img.h - s) * 0.5f, s, side);
            }
        }
        if (facePx_.empty()) return false;
        g.image(facePx_, side, side, Box{std::round(b.x), std::round(b.y), static_cast<float>(side), static_cast<float>(side)}, side * 0.5f);
        return true;
    }
    Box faceBox() const { const float w = std::min(dp(360), w_ - dp(48)), h = dp(account && account->hasFace() ? 196 : 136); return Box{std::round((w_ - w) * 0.5f), std::round((h_ - h) * 0.5f), w, h}; }
    Box faceRow(int i) const { const Box p = faceBox(); return Box{p.x + dp(16), p.y + dp(64) + dp(60) * static_cast<float>(i), p.w - dp(32), dp(50)}; }
    void drawFaceMenu(Painter& g) const {
        g.rrect(Box{0, 0, w_, h_}, 0, 0xB0000000u);
        const Box p = faceBox();
        g.rrect(p, dp(theme::kPanel), theme::kBar);
        g.text(font_, tr("Foto do perfil"), p.x + dp(24), p.y + dp(40), dp(19), theme::kStrong);
        pill(g, faceRow(0), Btn::Gallery, theme::kCell, theme::kActive, tr("Escolher na galeria"), theme::kStrong, false, 0, kPhotos);
        if (account && account->hasFace()) pill(g, faceRow(1), Btn::Unface, theme::kCell, theme::kActive, tr("Tirar a foto"), theme::kDanger, false, 0, kTrash);
    }
    Box cropBox() const { return Box{0, dp(64), w_, h_ - dp(64) - dp(84)}; }
    Box cropShut() const { const float w = std::min(dp(180), (w_ - dp(60)) * 0.5f); return Box{w_ * 0.5f - w - dp(6), h_ - dp(68), w, dp(50)}; }
    Box cropUse() const { const Box k = cropShut(); return Box{w_ * 0.5f + dp(6), k.y, k.w, k.h}; }
    void drawCrop(Painter& g) {
        g.rrect(Box{0, 0, w_, h_}, 0, 0xFF000000u);
        const std::string head = tr("Recorta a foto");
        g.text(font_, head, (w_ - font_.width(head, dp(18))) * 0.5f, dp(32), dp(18), 0xFFFFFFFFu);
        const std::string note = tr("Arrasta para mover, dois dedos para aproximar");
        g.text(font_, note, (w_ - font_.width(note, dp(12.5f))) * 0.5f, dp(52), dp(12.5f), 0xB3FFFFFFu);
        crop_.draw(g, cropBox(), density_);
        pill(g, cropShut(), Btn::Shut, 0xFF2A2C31u, 0xFF3A3D44u, tr("Cancelar"), 0xFFFFFFFFu, false);
        pill(g, cropUse(), Btn::UseFace, theme::kBlue, theme::kActive, tr("Usar esta foto"), theme::kWhite, false);
    }
    void drawInterface(Painter& g) {
        title(g, tr("Posição"), {}, dp(62));
        static constexpr Sign kSides[4] = {Sign::BarTop, Sign::BarBottom, Sign::ToolsLeft, Sign::ToolsRight};
        for (int i = 0; i < 4; ++i) {
            const Box b = sideBox(i);
            const bool on = i < 2 ? board_.look.bottom == (i == 1) : board_.look.right == (i == 3);
            g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kPaper);
            ui::sign(g, kSides[i], b, dp(18), on ? theme::kDark : theme::kInk);
        }
        title(g, tr("Transparência"), std::to_string(100 - board_.look.opacity) + "%", dp(120));
        const Box o = opacityBox();
        const float x0 = o.x + dp(9), x1 = o.x + o.w - dp(9), cy = o.y + o.h * 0.5f, at = x0 + (x1 - x0) * static_cast<float>(100 - board_.look.opacity) / static_cast<float>(100 - organize::kLeast);
        g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
        g.line(x0, cy, at, cy, dp(4), theme::kBlue);
        g.circle(at, cy, dp(9), theme::kInk);
        title(g, tr("Cor da interface"), tr(tone_.is().name), dp(166));
        for (int i = 0; i < tones::kOwn; ++i) {
            const Box b = toneBox(i);
            const tones::Colors c = tones::colors(tones::Tone{i, tone_.hue});
            g.rrect(b, dp(theme::kKey), c.bar);
            g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, dp(6), c.act);
            g.border(b, dp(theme::kKey), tone_.which == i ? dp(2) : dp(1), tone_.which == i ? theme::kAccent : theme::kPress);
        }
        hues(g, hueBox(), tone_.hue, tone_.which == tones::kOwn, [](float hue) { return tones::fromHsl(hue, 0.55f, 0.55f); });
        title(g, tr("Cor de destaque"), tr(tone_.accentName().c_str()), dp(277));
        for (int i = 0; i <= tones::kAccentCount; ++i) {
            const Box b = accentBox(i);
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
            const bool on = tone_.act == (i ? tones::kAccents[i - 1].hue : -1);
            if (on) g.circle(cx, cy, dp(13), theme::kInk);
            if (on) g.circle(cx, cy, dp(11.5f), theme::kBack);
            const tones::Colors c = tones::plain(tone_);
            if (!i) g.circle(cx, cy, dp(9.5f), c.outline);  // a que acompanha a interface: a cor dela, com o destaque no meio
            g.circle(cx, cy, dp(i ? 9.5f : 5.5f), i ? tones::actOf(static_cast<float>(tones::kAccents[i - 1].hue)) : c.act);
        }
        bool named = tone_.act < 0;
        for (const tones::Accent& a : tones::kAccents) named = named || a.hue == tone_.act;
        hues(g, accentHueBox(), std::max(0, tone_.act), !named, tones::actOf);
        preview(g);
    }
    void drawTongue(Painter& g) const {
        heading(g, tr("Língua"), tr("Os menus e os avisos da app."));
        for (int i = 0; i <= lang::kTongues; ++i) {
            const Box b = rowBox(i);
            const bool on = lang::state().chosen == i - 1;
            g.rrect(b, b.h * 0.5f, on ? theme::kCell : down_.b == Btn::Speak && down_.i == i ? theme::kPress : theme::kDark);
            const std::string name = i ? std::string(lang::kTongueNames[i - 1]) : lang::with(tr("Automático (%)"), {lang::kTongueNames[lang::state().device]});
            g.text(font_, name, b.x + dp(20), b.y + b.h * 0.5f + dp(theme::kText) * 0.36f, dp(theme::kText), on ? theme::kStrong : theme::kInk);
            if (on) ui::sign(g, Sign::Check, Box{b.x + b.w - dp(40), b.y, dp(20), b.h}, dp(16), theme::kBlue);
        }
    }
    /** O retângulo da Nuvem e cópias, por baixo do título: é aqui que o painel da nuvem se desenha. */
    Box cloudBox() const { return Box{left(), dp(112), w_ - left() - dp(16), h_ - dp(112 + 12)}; }
    void drawCloud(Painter& g) {
        heading(g, tr("Nuvem e cópias"), {});
        cloud.draw(g);
    }
    void drawAccount(Painter& g) const {
        if (!account) { heading(g, tr("Conta"), tr("Esta versão não tem contas.")); return; }
        const bool work = account->busy();
        if (!account->signedIn()) {
            {  // sem sessão, tudo ao meio da área à direita da coluna, como nos ecrãs de entrar
                const std::string head = tr("Entra na tua conta");
                g.text(font_, head, mid() - font_.width(head, dp(22)) * 0.5f, dp(100), dp(22), theme::kStrong);
            }
            if (google) pill(g, googleBox(), Btn::Google, theme::kWhite, 0xFFE8EAEDu, tr("Continuar com o Google"), 0xFF1F1F1Fu, true, 0xFF747775u);
            pill(g, mailBox(), Btn::Mail, theme::kCell, theme::kActive, tr("Continuar com o email"), theme::kStrong, false, 0, kMail);
            const Box k = joinBox();
            if (down_.b == Btn::Join) g.rrect(k, k.h * 0.5f, theme::kPress);
            const std::string a = tr("Ainda não tens conta?"), c = tr("Criar conta");
            const float size = dp(13.5f), wa = font_.width(a + " ", size), tx = k.x + (k.w - wa - font_.width(c, size)) * 0.5f, ty = k.y + k.h * 0.5f + size * 0.36f;
            g.text(font_, a + " ", tx, ty, size, theme::kSoft);
            g.text(font_, c, tx + wa, ty, size, theme::kBlue);
            return;
        }
        // à esquerda quem é (a foto grande, o nome, o email e o plano); à direita o que se faz, por grupos: perfil, plano, sessão; apagar à parte
        const Box m = arriving(meBox(), 0);
        g.rrect(m, dp(theme::kPanel), theme::kCell);
        const Box f = arriving(faceAt(), 0);
        {
            const float r = f.w * 0.5f, cx = f.x + r, cy = f.y + r;
            if (down_.b == Btn::Face) g.circle(cx, cy, r + dp(4), theme::kActive);
            if (!drawFace(g, f)) {  // sem foto, a inicial
                g.circle(cx, cy, r, theme::kBlue);
                const std::string& who = account->person().empty() ? account->email() : account->person();
                std::string first = who.empty() ? std::string("?") : who.substr(0, (static_cast<unsigned char>(who[0]) >> 5) == 6 ? 2 : (static_cast<unsigned char>(who[0]) >> 4) == 14 ? 3 : 1);
                if (first.size() == 1) first[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(first[0])));
                g.text(font_, first, cx - font_.width(first, dp(46)) * 0.5f, cy + dp(46) * 0.36f, dp(46), theme::kWhite);
            }
            const float kx = cx + r * 0.71f, ky = cy + r * 0.71f;  // a máquina: a foto muda-se aqui
            g.circle(kx, ky, dp(16), theme::kCell);
            g.circle(kx, ky, dp(13.5f), theme::kBlue);
            g.icon(kCamera, Box{kx - dp(8), ky - dp(8), dp(16), dp(16)}, dp(15), theme::kWhite);
        }
        {
            const float room = m.w - dp(28), cx = m.x + m.w * 0.5f;
            float y = f.y + f.h + dp(32);
            const bool named = !account->person().empty();
            const std::string name = named ? account->person() : tr("Pôr o teu nome");
            const float ns = fits(name, dp(named ? 19.f : 16.f), room);
            g.text(font_, name, cx - font_.width(name, ns) * 0.5f, y, ns, named ? theme::kStrong : theme::kBlue);
            y += dp(21);
            const float es = fits(account->email(), dp(12.5f), room);
            g.text(font_, account->email(), cx - font_.width(account->email(), es) * 0.5f, y, es, theme::kSoft);
            const std::string plan = planName();
            const float ps = dp(12), pw = font_.width(plan, ps) + dp(24);
            const Box chip{cx - pw * 0.5f, y + dp(14), pw, dp(24)};
            g.rrect(chip, chip.h * 0.5f, pro::on() ? ((theme::kBlue & 0xFFFFFFu) | 0x38000000u) : theme::kPress);
            g.text(font_, plan, chip.x + dp(12), chip.y + chip.h * 0.5f + ps * 0.36f, ps, pro::on() ? theme::kBlue : theme::kSoft);
        }
        // os grupos: cada um um bloco; dentro, linhas com uma risca entre elas
        for (int k = 0; k < 3; ++k) {
            const Box b = arriving(groupBox(k), 1 + k);
            g.rrect(b, dp(theme::kPanel), theme::kCell);
        }
        for (int i = 0; i < kRows; ++i) {  // uma linha por grupo: o nome, o plano, sair
            const Box r = arriving(rowAt(i), 1 + kGroupOf[i]);
            const Btn k = kRowBtn[i];
            if (down_.b == k) g.rrect(r, dp(theme::kPanel), theme::kActive);
            const char* icon = i == 0 ? kPartIcon[0] : i == 1 ? kCrown : kLeave;
            const float cy = r.y + r.h * 0.5f;
            g.icon(icon, Box{r.x + dp(16), cy - dp(11), dp(22), dp(22)}, dp(21), i == 2 ? theme::kSoft : theme::kInk);
            const std::string label = i == 0 ? tr("Nome") : i == 1 ? tr("O teu plano") : work ? tr("Um momento…") : tr("Terminar sessão");
            const float ls = dp(theme::kText);
            g.text(font_, label, r.x + dp(52), cy + ls * 0.36f, ls, theme::kStrong);
            if (i == 2) continue;
            const std::string value = i == 0 ? (account->person().empty() ? tr("Pôr o teu nome") : account->person()) : planName();
            const float right = r.x + r.w - dp(36), room = right - (r.x + dp(52) + font_.width(label, ls) + dp(16));
            const float vs = fits(value, dp(13.5f), room);
            const bool blue = (i == 0 && account->person().empty()) || (i == 1 && pro::on());
            g.text(font_, value, right - font_.width(value, vs), cy + vs * 0.36f, vs, blue ? theme::kBlue : theme::kSoft);
            g.icon(kMore, Box{r.x + r.w - dp(32), cy - dp(10), dp(20), dp(20)}, dp(18), theme::kDim);
        }
        const Box e = arriving(eraseBox(), 3);  // à parte, em baixo, a vermelho e pequeno: apagar não é o mesmo que sair
        if (down_.b == Btn::Erase) g.rrect(e, e.h * 0.5f, theme::kPress);
        g.text(font_, tr("Apagar a conta"), e.x + dp(16), e.y + e.h * 0.5f + dp(13) * 0.36f, dp(13), theme::kDanger);
    }
    /** A pergunta antes de apagar a conta: o que se perde, e um botão que tem de se segurar até encher. */
    void drawSure(Painter& g) const {
        g.rrect(Box{0, 0, w_, h_}, 0, 0xB0000000u);
        const Box p = sureBox();
        g.rrect(p, dp(theme::kPanel), theme::kBar);
        const float x = p.x + dp(24), w = p.w - dp(48);
        g.text(font_, leaving_ ? tr("Terminar sessão?") : tr("Apagar a conta?"), x, p.y + dp(40), dp(20), theme::kStrong);
        float y = p.y + dp(72);
        if (sure_) {
            y = story(g, tr("A conta e o Pro que está nela apagam-se para sempre, e um Pro pago não volta."), x, y, dp(13.5f), w, theme::kInk);
            y = story(g, tr("Os teus projetos ficam na app."), x, y + dp(2), dp(13.5f), w, theme::kSoft);
        }
        for (const std::string& line : cloudLines()) y = story(g, line, x, y + dp(2), dp(13.5f), w, theme::kInk);  // o que a nuvem ainda não tem, e o que só ela tem
        if (const Box b = bringBox(); b.w > 0) {
            if (down_.b == Btn::Bring) g.rrect(b, b.h * 0.5f, theme::kPress);
            g.text(font_, tr("Trazer tudo primeiro"), b.x + dp(12), b.y + b.h * 0.5f + dp(14) * 0.36f, dp(14), theme::kBlue);
        }
        const Box k = keepBox(), s = sureKey();
        g.rrect(k, k.h * 0.5f, down_.b == Btn::Keep ? theme::kActive : theme::kCell);
        g.text(font_, tr("Cancelar"), k.x + (k.w - font_.width(tr("Cancelar"), dp(15))) * 0.5f, k.y + k.h * 0.5f + dp(15) * 0.36f, dp(15), theme::kStrong);
        if (leaving_) {
            g.rrect(s, s.h * 0.5f, down_.b == Btn::Leave ? theme::kActive : theme::kBlue);
            const std::string word = tr("Terminar sessão");
            g.text(font_, word, s.x + (s.w - font_.width(word, dp(15))) * 0.5f, s.y + s.h * 0.5f + dp(15) * 0.36f, dp(15), theme::kWhite);
            return;
        }
        g.rrect(s, s.h * 0.5f, (theme::kDanger & 0xFFFFFFu) | 0x38000000u);
        if (ptr_ >= 0 && down_.b == Btn::Sure) {  // enche da esquerda para a direita enquanto se segura
            const float u = std::min(1.f, static_cast<float>(last_ - downT_) / static_cast<float>(kEraseMs));
            g.clip(Box{s.x, s.y, s.w * u, s.h});
            g.rrect(s, s.h * 0.5f, theme::kDanger);
            g.unclip();
        }
        const std::string word = ptr_ >= 0 && down_.b == Btn::Sure ? tr("Continua a segurar…") : tr("Segura para apagar");
        g.text(font_, word, s.x + (s.w - font_.width(word, dp(15))) * 0.5f, s.y + s.h * 0.5f + dp(15) * 0.36f, dp(15), theme::kWhite);
    }
    /** Onde está um comando (para os testes). */
    Box boxOf(Btn b, int i = 0) const {
        for (const Zone& z : zones()) if (z.b == b && z.i == i) return z.box;
        return {};
    }

private:
    struct Zone { Box box{}; Btn b = Btn::None; int i = 0; };

    /** Uma régua de matizes; [on]: é ela que manda. */
    template <class Color> void hues(Painter& g, const Box& h, int hue, bool on, const Color& color) const {
        const float hy = h.y + h.h * 0.5f;
        constexpr int kSteps = 72;
        for (int i = 0; i < kSteps; ++i) {
            const float a = h.x + dp(9) + (h.w - dp(18)) * static_cast<float>(i) / kSteps, b = h.x + dp(9) + (h.w - dp(18)) * static_cast<float>(i + 1) / kSteps;
            g.rrect(Box{std::floor(a), hy - dp(5), std::ceil(b) - std::floor(a), dp(10)}, 0.f, color(static_cast<float>(i) * 360.f / kSteps));
        }
        const float hx = h.x + dp(9) + (h.w - dp(18)) * static_cast<float>(hue) / 359.f;
        g.circle(hx, hy, dp(on ? 11 : 9), on ? theme::kWhite : 0xB0FFFFFFu);
        g.circle(hx, hy, dp(on ? 8 : 6.5f), color(static_cast<float>(hue)));
    }

    /** O dedo está no painel da nuvem? */
    bool ours() const { return part_ == Part::Cloud && ptr_ >= 0 && down_.b == Btn::None; }
    float dp(float v) const { return v * density_; }
    static constexpr const char* kGlobe = "M11.99 2C6.47 2 2 6.48 2 12s4.47 10 9.99 10C17.52 22 22 17.52 22 12S17.52 2 11.99 2zm6.93 6h-2.95c-.32-1.25-.78-2.45-1.38-3.56 1.84.63 3.37 1.91 4.33 3.56zM12 4.04c.83 1.2 1.48 2.53 1.91 3.96h-3.82c.43-1.43 1.08-2.76 1.91-3.96zM4.26 14C4.1 13.36 4 12.69 4 12s.1-1.36.26-2h3.38c-.08.66-.14 1.32-.14 2s.06 1.34.14 2H4.26zm.82 2h2.95c.32 1.25.78 2.45 1.38 3.56-1.84-.63-3.37-1.9-4.33-3.56zm2.95-8H5.08c.96-1.66 2.49-2.93 4.33-3.56C8.81 5.55 8.35 6.75 8.03 8zM12 19.96c-.83-1.2-1.48-2.53-1.91-3.96h3.82c-.43 1.43-1.08 2.76-1.91 3.96zM14.34 14H9.66c-.09-.66-.16-1.32-.16-2s.07-1.35.16-2h4.68c.09.65.16 1.32.16 2s-.07 1.34-.16 2zm.25 5.56c.6-1.11 1.06-2.31 1.38-3.56h2.95c-.96 1.65-2.49 2.93-4.33 3.56zM16.36 14c.08-.66.14-1.32.14-2s-.06-1.34-.14-2h3.38c.16.64.26 1.31.26 2s-.1 1.36-.26 2h-3.38z";
    static constexpr float kSide = 196.f;
    float column() const { return w_ - dp(16 + kSide); }
    Box backBox() const { return Box{dp(10), dp(9), dp(36), dp(36)}; }
    Box doneBox() const { return Box{w_ - dp(16 + 122), dp(10), dp(122), dp(34)}; }
    Box resetBox() const { return Box{doneBox().x - dp(10 + 92), dp(10), dp(92), dp(34)}; }
    Box four(int i, float y, float h) const { const float w = (dp(kSide) - 3 * dp(6)) / 4.f; return Box{column() + static_cast<float>(i) * (w + dp(6)), y, w, h}; }
    Box rowBox(int i) const { return Box{left(), dp(124) + static_cast<float>(i) * dp(52), wide(), dp(44)}; }
    Box sideBox(int i) const { return four(i, dp(80), dp(34)); }
    Box opacityBox() const { return Box{column(), dp(134), dp(kSide), dp(28)}; }
    Box toneBox(int i) const { const float w = (dp(kSide) - 4 * dp(6)) / 5.f; return Box{column() + static_cast<float>(i % 5) * (w + dp(6)), dp(184) + static_cast<float>(i / 5) * dp(33), w, dp(28)}; }
    Box hueBox() const { return Box{column(), dp(247), dp(kSide), dp(26)}; }
    Box accentBox(int i) const { const float w = dp(kSide) / (tones::kAccentCount + 1); return Box{column() + static_cast<float>(i) * w, dp(294), w, dp(28)}; }
    Box accentHueBox() const { return Box{column(), dp(324), dp(kSide), dp(28)}; }
    Box room() const { const float w = column() - left() - dp(16); return Box{left(), dp(66), w, std::min(h_ - dp(66 + 14), w * h_ / std::max(1.f, w_))}; }
    static constexpr const char* kCamera = "M12 15.2a3.2 3.2 0 1 0 0-6.4 3.2 3.2 0 0 0 0 6.4zM9 2 7.17 4H4c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h16c1.1 0 2-.9 2-2V6c0-1.1-.9-2-2-2h-3.17L15 2H9zm3 15c-2.76 0-5-2.24-5-5s2.24-5 5-5 5 2.24 5 5-2.24 5-5 5z";
    static constexpr const char* kPhotos = "M21 19V5c0-1.1-.9-2-2-2H5c-1.1 0-2 .9-2 2v14c0 1.1.9 2 2 2h14c1.1 0 2-.9 2-2zM8.5 13.5l2.5 3.01L14.5 12l4.5 6H5l3.5-4.5z";
    static constexpr const char* kTrash = "M6 19c0 1.1.9 2 2 2h8c1.1 0 2-.9 2-2V7H6v12zM19 4h-3.5l-1-1h-5l-1 1H5v2h14V4z";
public:
    // o ícone do plano (escolhido pelo dono): uma coroa com uma barra por baixo, dentro de um círculo; traços de 1,6 a 1,85 para se ler a 21 dp
    static constexpr const char* kCrown = "M1 12A11 11 0 1 1 23 12A11 11 0 1 1 1 12Z M2.85 12A9.15 9.15 0 1 0 21.15 12A9.15 9.15 0 1 0 2.85 12Z M6.4 15.4 5.9 7.8 9.4 10.2 12 5.6 14.6 10.2 18.1 7.8 17.6 15.4Z M16.1 13.8 16.29 10.98 14.07 12.51 12 8.85 9.93 12.51 7.71 10.98 7.9 13.8Z M7.4 17H16.6A0.9 0.9 0 0 1 16.6 18.8H7.4A0.9 0.9 0 0 1 7.4 17Z";
private:
private:
    static constexpr const char* kLeave = "M17 7l-1.41 1.41L18.17 11H8v2h10.17l-2.58 2.58L17 17l5-5zM4 5h8V3H4c-1.1 0-2 .9-2 2v14c0 1.1.9 2 2 2h8v-2H4V5z";
    static constexpr const char* kMore = "M10 6L8.59 7.41 13.17 12l-4.58 4.59L10 18l6-6z";
    static constexpr const char* kPencil = "M3 17.25V21h3.75L17.81 9.94l-3.75-3.75L3 17.25zM20.71 7.04c.39-.39.39-1.02 0-1.41l-2.34-2.34c-.39-.39-1.02-.39-1.41 0l-1.83 1.83 3.75 3.75 1.83-1.83z";
    static constexpr const char* kMail = "M20 4H4c-1.1 0-1.99.9-1.99 2L2 18c0 1.1.9 2 2 2h16c1.1 0 2-.9 2-2V6c0-1.1-.9-2-2-2zm0 4l-8 5-8-5V6l8 5 8-5v2z";
    static constexpr float kRail = 156.f;
    static constexpr int64_t kEraseMs = 2000;
    static constexpr const char* kPartName[4] = {"Conta", "Interface", "Língua", "Nuvem e cópias"};
    static constexpr const char* kPartIcon[4] = {
        "M12 12c2.21 0 4-1.79 4-4s-1.79-4-4-4-4 1.79-4 4 1.79 4 4 4zm0 2c-2.67 0-8 1.34-8 4v2h16v-2c0-2.66-5.33-4-8-4z",
        "M3 5v14h18V5H3zm16 12H5V7h14v10zM7 9h4v6H7z",
        kGlobe,
        "M19.35 10.04C18.67 6.59 15.64 4 12 4 9.11 4 6.6 5.64 5.35 8.04 2.34 8.36 0 10.91 0 14c0 3.31 2.69 6 6 6h13c2.76 0 5-2.24 5-5 0-2.64-2.05-4.78-4.65-4.96z"};
    float left() const { return dp(16 + kRail + 20); }
    Box partBox(int i) const { return Box{dp(12), dp(62) + static_cast<float>(i) * dp(48), dp(kRail), dp(42)}; }
    float wide() const { return std::min(dp(460), w_ - left() - dp(24)); }
    /** O meio da área à direita da coluna. */
    float mid() const { return (left() + w_ - dp(16)) * 0.5f; }
    Box googleBox() const { return Box{mid() - wide() * 0.5f, dp(132), wide(), dp(50)}; }
    Box mailBox() const { return Box{mid() - wide() * 0.5f, dp(194), wide(), dp(50)}; }
    Box joinBox() const { return Box{mid() - wide() * 0.5f, dp(254), wide(), dp(36)}; }
    // a Conta com sessão: o perfil à esquerda, os grupos à direita
    // a foto muda-se tocando nela (à esquerda): não tem linha sua
    static constexpr int kRows = 3;
    static constexpr int kGroupOf[kRows] = {0, 1, 2};
    static constexpr Btn kRowBtn[kRows] = {Btn::Name, Btn::Pro, Btn::SignOut};
    static constexpr float kRowH = 56.f, kGap = 12.f;
    float top() const { return dp(62); }
    Box meBox() const { return Box{left(), top(), std::min(dp(236), (w_ - left() - dp(16 + 16)) * 0.42f), dp(kRows * kRowH + 2 * kGap + 18 + 36)}; }
    Box faceAt() const { const Box m = meBox(); const float d = std::round(std::min(dp(104), m.w - dp(48))); return Box{std::round(m.x + (m.w - d) * 0.5f), std::round(m.y + dp(22)), d, d}; }
    float listX() const { const Box m = meBox(); return m.x + m.w + dp(16); }
    float listW() const { return std::min(dp(400), w_ - dp(16) - listX()); }
    Box rowAt(int i) const { return Box{listX(), top() + dp(kRowH) * static_cast<float>(i) + dp(kGap) * static_cast<float>(kGroupOf[i]), listW(), dp(kRowH)}; }
    Box groupBox(int k) const { Box b{}; for (int i = 0; i < kRows; ++i) if (kGroupOf[i] == k) { const Box r = rowAt(i); b = b.w > 0 ? Box{b.x, b.y, b.w, r.y + r.h - b.y} : r; } return b; }
    Box eraseBox() const { const Box r = rowAt(kRows - 1); return Box{listX(), r.y + r.h + dp(18), std::min(listW(), dp(180)), dp(36)}; }
    std::string planName() const { return !account ? std::string() : account->kind() == "vitalicio" ? tr("Pro para sempre") : account->kind() == "anual" ? tr("Pro anual") : account->kind() == "mensal" ? tr("Pro mensal") : tr("Sem o Pro"); }
    /** Ao abrir a Conta, os blocos sobem um a um, em mola (como no Pro). */
    Box arriving(Box b, int order) const {
        if (calm) return b;
        const float ms = static_cast<float>(last_ - shownAt_) - 60.f * static_cast<float>(order);
        if (ms >= 1500.f) return b;
        const float t = std::max(0.f, ms) / 1000.f, w = 6.2831853f / 0.5f, z = 0.62f, wd = w * std::sqrt(1.f - z * z);
        const float k = 1.f - std::exp(-z * w * t) * (std::cos(wd * t) + z * w / wd * std::sin(wd * t));
        b.y += dp(26) * (1.f - k);
        return b;
    }
    /** O que a nuvem ainda não tem, e o que só ela tem (para avisar antes de sair ou de apagar a conta). */
    struct Unsynced { int pending = 0, there = 0; bool any() const { return pending > 0 || there > 0; } };
    Unsynced unsynced() const { return cloud.ferry && account && account->signedIn() ? Unsynced{cloud.ferry->pending(), cloud.ferry->onlyThere()} : Unsynced{}; }
    std::vector<std::string> cloudLines() const {
        const Unsynced u = unsynced();
        std::vector<std::string> l;
        if (u.pending == 1) l.push_back(tr("1 projeto ainda não está guardado na nuvem."));
        else if (u.pending > 1) l.push_back(lang::with(tr("% projetos ainda não estão guardados na nuvem."), {std::to_string(u.pending)}));
        if (u.there == 1) l.push_back(tr("1 projeto está só na nuvem."));
        else if (u.there > 1) l.push_back(lang::with(tr("% projetos estão só na nuvem."), {std::to_string(u.there)}));
        return l;
    }
    Box sureBox() const {
        const Unsynced u = unsynced();
        const float w = std::min(dp(440), w_ - dp(48)), lines = static_cast<float>((u.pending > 0) + (u.there > 0));
        const float h = std::min(h_ - dp(24), dp(leaving_ ? 150 : 250) + lines * dp(22) + (u.there > 0 ? dp(40) : 0.f));
        return Box{std::round((w_ - w) * 0.5f), std::round((h_ - h) * 0.5f), w, h};
    }
    /** Trazer o que só está na nuvem antes de sair ou de apagar. */
    Box bringBox() const {
        if (unsynced().there <= 0) return {};
        const Box k = keepBox();
        return Box{k.x - dp(12), k.y - dp(48), dp(220), dp(36)};
    }
    Box keepBox() const { const Box p = sureBox(); const float w = (p.w - dp(48 + 12)) * 0.5f; return Box{p.x + dp(24), p.y + p.h - dp(24 + 48), w, dp(48)}; }
    Box sureKey() const { const Box k = keepBox(); return Box{k.x + k.w + dp(12), k.y, k.w, k.h}; }
    /** Mudou alguma coisa que só fica ao confirmar? */
    bool staged() const { return !(choice() == was_) || part_ == Part::Interface || part_ == Part::Tongue; }
    float fits(const std::string& t, float size, float room) const { return size * std::min(1.f, room / std::max(1.f, font_.width(t, size))); }
    float story(Painter& g, const std::string& t, float x, float y, float size, float room, uint32_t ink) const {
        std::string line;
        const auto put = [&] { if (line.empty()) return; g.text(font_, line, x, y, size, ink); y += size * 1.45f; line.clear(); };
        for (size_t a = 0; a < t.size();) {
            const size_t b = std::min(t.find(' ', a), t.size());
            const std::string word = t.substr(a, b - a), next = line.empty() ? word : line + " " + word;
            if (!line.empty() && font_.width(next, size) > room) { put(); line = word; } else line = next;
            a = b + 1;
        }
        put();
        return y;
    }
    void heading(Painter& g, const char* t, const std::string& sub) const {
        g.text(font_, t, left(), dp(86), dp(22), theme::kStrong);
        if (!sub.empty()) g.text(font_, sub, left(), dp(108), fits(sub, dp(13), w_ - left() - dp(24)), theme::kSoft);
    }
    /** Um botão em pílula; com [gee], o G do Google à esquerda do texto. */
    void pill(Painter& g, Box b, Btn k, uint32_t fill, uint32_t down, const std::string& t, uint32_t ink, bool gee, uint32_t edge = 0, const char* icon = nullptr) const {
        if (down_.b == k) b = b.inset(dp(1.5f));
        g.rrect(b, b.h * 0.5f, down_.b == k ? down : fill);
        if (edge) g.border(b, b.h * 0.5f, dp(1), edge);
        const bool mark = gee || icon;
        const float size = fits(t, dp(15), b.w - dp(mark ? 60 : 30)), logo = mark ? dp(20) : 0.f, gap = mark ? dp(10) : 0.f, tw = logo + gap + font_.width(t, size), x = b.x + (b.w - tw) * 0.5f, cy = b.y + b.h * 0.5f;
        if (gee) ui::googleMark(g, x + logo * 0.5f, cy, logo);
        else if (icon) g.icon(icon, Box{x, cy - logo * 0.5f, logo, logo}, logo, ink);
        g.text(font_, t, x + logo + gap, cy + size * 0.36f, size, ink);
    }  // encostada em cima, como a coluna ao lado
    void place() { board_.layout(room(), w_, h_, density_); }

    std::vector<Zone> zones() const {
        if (sure_ || leaving_) {  // o último que acerta ganha
            std::vector<Zone> q{{Box{0, 0, w_, h_}, Btn::None}, {keepBox(), Btn::Keep}, {sureKey(), leaving_ ? Btn::Leave : Btn::Sure}};
            if (const Box b = bringBox(); b.w > 0) q.push_back({b, Btn::Bring});
            return q;
        }
        if (crop_.on()) return {{cropShut(), Btn::Shut}, {cropUse(), Btn::UseFace}};
        if (faceMenu_) {
            std::vector<Zone> f{{Box{0, 0, w_, h_}, Btn::Keep}, {faceBox(), Btn::None}, {faceRow(0), Btn::Gallery}};
            if (account && account->hasFace()) f.push_back({faceRow(1), Btn::Unface});
            return f;
        }
        std::vector<Zone> z{{backBox(), Btn::Back}};
        if (staged()) { if (part_ == Part::Interface || part_ == Part::Tongue) z.push_back({resetBox(), Btn::Reset}); z.push_back({doneBox(), Btn::Done}); }
        for (int i = 0; i < static_cast<int>(Part::kParts); ++i) z.push_back({partBox(i), Btn::Part, i});
        if (part_ == Part::Interface) {
            for (const Zone& q : std::initializer_list<Zone>{{room(), Btn::Board}, {opacityBox(), Btn::Opacity}, {hueBox(), Btn::Hue}, {accentHueBox(), Btn::AccentHue}}) z.push_back(q);
            for (int i = 0; i < 4; ++i) z.push_back({sideBox(i), Btn::Side, i});
            for (int i = 0; i < tones::kOwn; ++i) z.push_back({toneBox(i), Btn::Tone, i});
            for (int i = 0; i <= tones::kAccentCount; ++i) z.push_back({accentBox(i), Btn::Accent, i});
        } else if (part_ == Part::Tongue) {
            for (int i = 0; i <= lang::kTongues; ++i) z.push_back({rowBox(i), Btn::Speak, i});
        } else if (part_ == Part::Account && account && !account->busy()) {
            if (!account->signedIn()) {
                if (google) z.push_back({googleBox(), Btn::Google});
                z.push_back({mailBox(), Btn::Mail});
                z.push_back({joinBox(), Btn::Join});
            } else {
                const Box f = faceAt();
                z.push_back({Box{f.x - dp(8), f.y - dp(8), f.w + dp(16), f.h + dp(16)}, Btn::Face, 0});
                for (int i = 0; i < kRows; ++i) z.push_back({rowAt(i), kRowBtn[i]});
                z.push_back({eraseBox(), Btn::Erase});
            }
        }
        return z;
    }
    void slide(float x) {
        const Box& b = down_.box;
        const float u = std::max(0.f, std::min(1.f, (x - b.x - dp(9)) / std::max(1.f, b.w - dp(18))));
        if (down_.b == Btn::Opacity) board_.look.opacity = 100 - static_cast<int>(std::lround(u * static_cast<float>(100 - organize::kLeast)));
        if (down_.b == Btn::Hue) { tone_.which = tones::kOwn; tone_.hue = static_cast<int>(std::lround(u * 359.f)); tones::wear(tone_); }
        if (down_.b == Btn::AccentHue) { tone_.act = static_cast<int>(std::lround(u * 359.f)); tones::wear(tone_); }
    }

    void title(Painter& g, const char* s, const std::string& value, float y) const {
        const float ts = dp(theme::kNote);
        g.text(font_, s, column(), y + ts, ts, theme::kSoft);
        if (!value.empty()) g.text(font_, value, column() + dp(kSide) - font_.width(value, ts), y + ts, ts, theme::kInk);
    }
    void key(Painter& g, const Box& b, const char* s, Sign icon, Btn k, uint32_t color) const {
        const bool on = down_.b == k;
        const uint32_t ink = on ? theme::kDark : color == theme::kBlue ? theme::kWhite : theme::kStrong;
        const float ts = dp(theme::kText), wide = font_.width(s, ts) + dp(22), x = b.x + (b.w - wide) * 0.5f;
        g.rrect(b, dp(theme::kKey), on ? theme::kAccent : color);
        ui::sign(g, icon, Box{x - dp(2), b.y, dp(18), b.h}, dp(17), ink);
        g.text(font_, s, x + dp(22), b.y + b.h * 0.5f + ts * 0.36f, ts, ink);
    }

    /** O ecrã de desenho em ponto pequeno: a folha e um traço por trás, para se ver a transparência. */
    void preview(Painter& g) {
        organize::Board& b = board_;
        place();
        const float k = b.k();
        const Box& s = b.screen();
        g.clip(s);
        g.rrect(s, 0.f, tones::colors(tone_).around);
        const float ph = s.h * 0.92f, pw = std::min(s.w * 0.86f, ph * 16.f / 9.f);
        g.rrect(Box{s.x + (s.w - pw) * 0.5f, s.y + (s.h - ph) * 0.5f, pw, ph}, 0.f, theme::kWhite);
        float px = 0, py = 0;
        for (int i = 0; i <= 60; ++i) {
            const float u = static_cast<float>(i) / 60.f, x = s.x + s.w * (0.02f + 0.96f * u), y = s.y + s.h * (0.5f + 0.42f * std::sin(u * 12.6f));
            if (i) g.line(px, py, x, y, dp(5) * k, 0xFF4A4E56u);
            px = x; py = y;
        }
        const uint32_t back = (theme::kBar & 0xFFFFFFu) | static_cast<uint32_t>(b.look.opacity * 255 / 100) << 24;
        for (const Box& c : {b.bar(), b.panel()}) g.rrect(c, dp(theme::kPanel) * k, back);
        const Box B = b.bar();
        for (int row = 0; row < 2; ++row) {
            const float y = B.y + (dp(4) + static_cast<float>(row) * dp(33)) * k, right = B.x + B.w - dp(70) * k;
            const Box n{B.x + dp(37) * k, y, dp(92) * k, dp(30) * k};
            g.rrect(n, dp(theme::kKey) * k, row ? theme::kTint : theme::kTintOn);
            g.text(font_, row ? tr("Camada 1") : tr("Camada 2"), n.x + dp(8) * k, n.y + n.h * 0.5f + dp(4) * k, dp(11) * k, theme::kStrong);
            for (float x = B.x + dp(133.5f) * k; x + dp(38) * k <= right; x += dp(41) * k) g.rrect(Box{x, y, dp(38) * k, dp(30) * k}, dp(theme::kCel) * k, theme::kTint);
        }
        const int to = b.target();
        if (to >= 0) { const Box t = b.homes()[static_cast<size_t>(to)]; g.rrect(t.inset(-dp(2) * k), dp(theme::kKey) * k, theme::kBlue); }
        for (int i = 0; i < organize::kSlots; ++i) if (!b.carried(i)) button(g, b.look.places[static_cast<size_t>(i)], b.shown(i), k);
        for (int i = 0; i < organize::kSlots; ++i) {
            if (!b.carried(i)) continue;
            Box c = b.shown(i);
            c = Box{c.x + c.w * 0.5f - dp(18) * k, c.y - dp(3) * k, dp(36) * k, dp(36) * k};  // na mão fica um pouco maior
            g.rrect(c, dp(theme::kKey) * k, theme::kBar);
            button(g, b.look.places[static_cast<size_t>(i)], c, k * 1.2f);
            g.border(c, dp(theme::kKey) * k, dp(1.5f), theme::kBlue);
        }
        g.unclip();
        if (!tried_) {
            const char* const hint = tr("Arrasta os botões, a timeline ou as ferramentas");
            const float hs = dp(theme::kNote), hw = font_.width(hint, hs) + dp(20);
            const Box h{s.x + (s.w - hw) * 0.5f, s.y + (s.h - dp(26)) * 0.5f, hw, dp(26)};
            g.rrect(h, dp(theme::kKey), 0xE01B1E24u);
            g.text(font_, hint, h.x + dp(10), h.y + h.h * 0.5f + hs * 0.36f, hs, theme::kWhite);
        }
    }
    void button(Painter& g, int which, const Box& b, float k) const {
        if (static_cast<ui::Tool>(which) == ui::Tool::Swatch) {
            g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, dp(15) * k, theme::kInk);
            g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, dp(13) * k, 0xFF26282Cu);
            return;
        }
        g.rrect(b, dp(theme::kKey) * k, theme::kTint);
        ui::glyph(g, static_cast<ui::Tool>(which), b, dp(b.w > dp(35) * k ? 18.f : 15.f) * k, dp(k), theme::kInk);
    }

    const float& density_;
    const font::Font& font_;
    float w_ = 1, h_ = 1;
    organize::Board board_;
    tones::Tone tone_;
    Choice was_;
    Zone down_;
    int ptr_ = -1;
    float x0_ = 0, y0_ = 0;
    int64_t downT_ = 0, last_ = 0, shownAt_ = 0;
    Part part_ = Part::Interface;
    Want want_ = Want::None;
    bool sure_ = false;    // a pergunta antes de apagar a conta
    bool leaving_ = false; // a pergunta antes de sair, quando a nuvem e a app não estão iguais
    bool faceMenu_ = false;  // a foto: escolher outra ou tirá-la
    avatar::Cropper crop_;   // a foto escolhida, a recortar
    mutable int faceSerial_ = -1, faceSide_ = 0;  // a foto pronta para a roda (só se refaz quando muda)
    mutable std::vector<uint8_t> facePx_;
    bool erasing_ = false; // segurou até encher: apaga logo que a conta esteja livre
    bool held_ = false, dragged_ = false, tried_ = false, moving_ = false;
    std::string told_;
};

}  // namespace studio::settings
