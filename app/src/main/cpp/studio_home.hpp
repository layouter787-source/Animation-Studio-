// O ecrã dos projetos: a lista com as capas, criar, abrir, mudar o nome, duplicar, arrumar em pastas, apagar e recuperar. Só desenha e responde ao dedo;
// abrir e criar pede-os a quem tem a sessão ([take]). Cada cartão pinta-se uma vez e guarda-se: deslizar a lista só os copia.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <functional>
#include <future>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "studio_lang.hpp"
#include "studio_counter.hpp"
#include "studio_pro.hpp"
#include "studio_field.hpp"
#include "studio_learn.hpp"
#include "studio_album.hpp"
#include "studio_cover.hpp"
#include "studio_dthumb.hpp"
#include "studio_painter.hpp"
#include "studio_settings.hpp"
#include "studio_shelf.hpp"
#include "studio_typing.hpp"

namespace studio::home {

using ui::Box;
using ui::Painter;
namespace theme = ui::theme;

struct Format { const char* name; const char* brief; const char* ratio; int w, h; };
/** Os formatos mais usados; o último fica com as medidas que se escreverem. */
constexpr Format kFormats[] = {
    {"YouTube", "YouTube", "16:9", 1920, 1080},
    {"TikTok, Reels, Shorts", "TikTok", "9:16", 1080, 1920},
    {"Quadrado", "Quadrado", "1:1", 1080, 1080},
    {"Retrato", "Retrato", "4:5", 1080, 1350},
    {"À medida", "À medida", "", 0, 0},
};
constexpr int kFormatCount = 5, kCustom = 4;
constexpr int kRates[] = {6, 8, 12, 15, 24, 25, 30, 60};  // e, a seguir, a que a pessoa escrever
constexpr int kMostRate = 60;
constexpr int kRateCount = 8;

enum class Btn : int { None, Swallow, Card, More, New, Bin, Settings, Back, Item, Yes, No, Format, Rate, OwnRate, Name, Width, Height, Create, Paper, Field, Clear, Import, Photo, Album, Files, From, Folder, FolderMore, NewFolder, Place, Learn, Lesson, Mode, Sector, Empty, Pro };
enum class Page : int { Projects, Bin, New, Settings, Learn, Pro };
enum class Sheet : int { None, Menu, Write, Discard, Destroy, Album, Zip, From, Move, Break, Empty };

struct Hit {
    Btn b = Btn::None;
    int i = -1;
    bool operator==(const Hit& o) const { return b == o.b && i == o.i; }
};

/** O que se pede a quem tem a sessão. */
struct Want {
    enum Kind { None, Open, Create, Learn } kind = None;
    std::string id, name;
    int w = 0, h = 0, fps = 0, paper = 0;  // [w] x [h]: o quadro; [paper]: field::Paper
    bool sharing = false;  // abrir já com o painel de exportar
    int lesson = 0;
    bool puppet = false;   // modo Boneco: um esqueleto para todas as camadas
    bool solid = false;    // uma cena 3D
    bool cut = false;      // um vídeo do setor de edição
    bool photo = false;    // uma fotografia do setor delas
};
/** O que se escolheu na galeria para um vídeo novo, ou para uma fotografia ([photo]). */
struct Haul {
    std::vector<media::Entry> films;
    std::vector<media::Loader::Want> images;
    bool photo = false;
    bool empty() const { return films.empty() && images.empty(); }
};

/** Os setores da app. Cada um tem a sua página, os seus projetos. */
enum class Sector : int { Motion, Solid, Cut, Photo };
// Os setores que só se criam com o Pro (a Fotografia e o Movimento são de todos).
inline bool paid(Sector s) { return s == Sector::Solid || s == Sector::Cut; }
constexpr int kSectors = 4;

class Home {
public:
    float density = 2.f;
    media::Source* photos = nullptr;  // a galeria do telemóvel
    std::function<settings::Choice()> chosenLook;  // a arrumação e a cor da interface, como estão e como passam a ser
    std::function<void(const settings::Choice&)> chooseLook;
    /** O balcão do Pro; sem licença nenhuma ligada, não se mostra. */
    counter::Counter& pro() { return pro_; }
    /** Mostra o Pro a partir da ferramenta [f]. Quando se sair, volta-se à página onde se estava e, se for caso disso, faz-se [then]. */
    void offer(int f, Want then = {}) {
        if (page_ != Page::Pro) behind_ = page_;
        then_ = std::move(then);
        pro_.open(f);
        turn(Page::Pro);
    }
    /** O que se passou com a conta. */
    void told(pro::News n, int64_t t) {
        // o link do email voltou à app: a senha nova, ou entrar depois de confirmar, escolhem-se no ecrã da conta
        if (page_ != Page::Pro && (n == pro::News::Recover || n == pro::News::Confirmed)) offer(0);
        if (page_ == Page::Pro) pro_.told(n);
        else if (n != pro::News::None && n != pro::News::In && n != pro::News::Sent) say(counter::Counter::words(n), t, 5000);
    }
    static constexpr int64_t kLongPressMs = 420, kToastMs = 2200, kSlideMs = 360;
    static constexpr uint64_t kHeavy = 50000000;

    Home(shelf::Shelf& s, const font::Font& f) : shelf_(s), font_(f) { refresh(); }

    void layout(int w, int h) { if (w != w_ || h != h_) { w_ = w; h_ = h; settings_.layout(w, h); pro_.layout(w, h); cards_.clear(); clampScroll(); } }
    /** Volta a ler a pasta (ao voltar de um projeto, por exemplo). */
    void refresh() {
        list_ = page_ == Page::Bin ? shelf_.trash() : shelf_.list();
        all_ = shelf_.folders();
        for (shelf::Card& c : list_) if (!known(c.folder)) c.folder.clear();
        if (!known(folder_)) folder_.clear();
        folders_.clear();
        if (page_ != Page::Bin) {
            if (folder_.empty()) for (const shelf::Folder& f : all_) {
                Group g{f, 0, {}};
                bool other = false;
                for (const shelf::Card& c : list_) if (c.folder == f.id) { if (sectorOf(c) != sector_) other = true; else if (++g.count <= 4) g.first.push_back(c); }
                if (g.count || !other) folders_.push_back(std::move(g));  // uma pasta só com coisas do outro setor vê-se lá
            }
            list_.erase(std::remove_if(list_.begin(), list_.end(), [&](const shelf::Card& c) { return c.folder != folder_ || sectorOf(c) != sector_; }), list_.end());
        }
        binned_ = page_ == Page::Bin ? list_.size() : shelf_.trash().size();
        clampScroll();
    }
    /** A estante mudou sem ser por aqui (a nuvem trouxe ou levou alguma coisa): a lista lê-se outra vez, logo que não haja nenhum projeto na mão nem menu aberto. */
    void stirred() { stirred_ = true; }
    /** Está-se a ver o painel da nuvem? Lá já se vê tudo o que chega. */
    bool cloudy() const { return page_ == Page::Settings && settings_.part() == settings::Part::Cloud; }
    /** As capas mudaram. */
    void recover() { cards_.clear(); }
    /** Sai das definições sem guardar, se lá se está. */
    void settle() { if (page_ == Page::Settings) { settings_.leave(); turn(Page::Projects); } }
    settings::Settings& options() { return settings_; }
    void show() { settle(); page_ = Page::Projects; sheet_ = Sheet::None; busy_.clear(); scroll_ = speed_ = 0; release(); refresh(); }
    /** A lista dos tutoriais. */
    void teach() { show(); turn(Page::Learn); }
    /** As lições já feitas: um ficheiro com um nome por linha. */
    std::string learnedFile;
    void learned(const std::string& id) {
        if (id.empty() || known_.count(id)) return;
        known_.insert(id);
        if (std::FILE* f = learnedFile.empty() ? nullptr : std::fopen(learnedFile.c_str(), "ab")) { std::fprintf(f, "%s\n", id.c_str()); std::fclose(f); }
    }
    bool knows(const std::string& id) const { return known_.count(id) > 0; }
    void readLearned(const std::string& path) {
        learnedFile = path;
        if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
            char line[64];
            while (std::fgets(line, sizeof line, f)) { std::string s(line); while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); if (!s.empty()) known_.insert(s); }
            std::fclose(f);
        }
    }
    void say(const std::string& text, int64_t tMs, int64_t ms = kToastMs) { toast_ = text; toastUntil_ = tMs + ms; }
    /** Um aviso no meio do ecrã enquanto se faz algo demorado; vazio = acabou. */
    void busy(const std::string& text) { busy_ = text; }
    const std::string& busyText() const { return busy_; }

    Page page() const { return page_; }
    Sector sector() const { return sector_; }
    static Sector sectorOf(const shelf::Card& c) { return c.solid ? Sector::Solid : c.cut ? Sector::Cut : c.photo ? Sector::Photo : Sector::Motion; }
    /** Muda de setor. [smooth]: a página nova desliza por cima da antiga. */
    void go(Sector to, bool smooth = true) {
        if (to == sector_ && page_ == Page::Projects) return;
        const int way = to >= sector_ ? 1 : -1;
        if (smooth && w_ > 0 && parting) { parting(); smooth = false; }  // a GPU trata da passagem
        if (smooth && w_ > 0) { was_.resize(static_cast<size_t>(w_) * h_ * 4); paint(was_.data(), w_ * 4); }
        from_ = sector_;
        sector_ = to;
        folder_.clear();
        turn(Page::Projects);
        slide_ = smooth && w_ > 0 ? way : 0;
        slideAt_ = last_; slideU_ = 0;
        if (std::FILE* f = sectorFile.empty() ? nullptr : std::fopen(sectorFile.c_str(), "wb")) { std::fprintf(f, "%d\n", static_cast<int>(to)); std::fclose(f); }
    }
    /** Vai-se mudar de página ou de setor: quem anima a passagem fotografa o ecrã como está. Sem isto, os setores deslizam aqui. */
    std::function<void()> parting;
    int shown() const { return static_cast<int>(page_); }
    /** O cartão de [id], se estiver à vista; e onde se tocou da última vez. */
    Box seat(const std::string& id) const {
        for (size_t i = 0; !id.empty() && page_ == Page::Projects && i < list_.size(); ++i) if (list_[i].id == id) { Box b = cardBox(static_cast<int>(i)); b.h = coverH(); if (b.y + b.h > topBar().h && b.y < static_cast<float>(h_)) return b; }
        return {};
    }
    Box touched() const { return touched_; }
    bool onCard() const { return onCard_; }
    Box tab(int sector) const { return sectorBox(sector); }
    float railWide() const { return rail(); }
    /** Onde se guarda o último setor aberto. */
    std::string sectorFile;
    void readSector(const std::string& path) {
        int n = 0;
        if (std::FILE* f = std::fopen(path.c_str(), "rb")) { if (std::fscanf(f, "%d", &n) != 1) n = 0; std::fclose(f); }
        if (n > 0 && n < kSectors) go(static_cast<Sector>(n), false);
        sectorFile = path;
    }
    Sheet sheet() const { return sheet_; }
    /** Os projetos à vista: os da pasta aberta, ou os que não estão em nenhuma. */
    const std::vector<shelf::Card>& cards() const { return list_; }
    /** Uma pasta como se vê na lista: quantos projetos tem e os primeiros, para as capas. */
    struct Group { shelf::Folder is; int count = 0; std::vector<shelf::Card> first; };
    const std::vector<Group>& folders() const { return folders_; }
    /** A pasta aberta; vazio = nenhuma. O que se cria ou importa fica nela. */
    const std::string& folder() const { return folder_; }
    /** Pede [w], como se se tivesse tocado no ecrã. */
    void ask(Want w) { want_ = std::move(w); }
    Want take() { Want w = std::move(want_); want_ = Want{}; return w; }
    /** O que se quer importar para um projeto novo; vazio = nada. Lê-se uma vez. */
    media::Finder::Open takeSeek() { return std::exchange(seek_, nullptr); }
    Haul takeHaul() { return std::exchange(haul_, {}); }
    /** O próximo ecrã tem de vir já (a lista a deslizar)? */
    bool moving() const { return slide_ != 0 || speed_ != 0 || edge() != 0 || (page_ == Page::Settings && settings_.moving()); }
    /** Há uma coisa a mexer devagar: basta acordar a cada imagem. */
    bool lively() const { return page_ == Page::Pro && pro_.alive(); }
    bool waiting() const { return (page_ == Page::Settings && settings_.waiting()) || (page_ == Page::Pro && pro_.waiting()) || copying_.valid() || album_.waiting() || sheet_ == Sheet::Album || !toast_.empty() || (ptr_ >= 0 && (down_.b == Btn::Card || down_.b == Btn::Folder)); }

    /** O campo onde se está a escrever, ou nulo: enquanto houver um, o teclado do telemóvel está aberto. */
    typing::Field* typing() { return page_ == Page::Pro ? pro_.typing() : sheet_ == Sheet::Write ? &field_ : nullptr; }
    /** Acabou-se de escrever: a tecla do teclado, o botão OK, ou o teclado fechou-se. */
    void endTyping() { if (page_ == Page::Pro) pro_.endTyping(); else if (sheet_ == Sheet::Write) finish(); }

    /** O botão de voltar do telemóvel. false = não há nada para fechar: sai-se da app. */
    bool back() {
        if (!busy_.empty()) return true;
        if (sheet_ != Sheet::None) { sheet_ = sheet_ == Sheet::Zip ? Sheet::From : Sheet::None; return true; }
        if (lifting_) { release(); return true; }
        if (page_ == Page::Settings) { if (!settings_.back()) settle(); return true; }
        if (page_ == Page::Pro) { if (!pro_.back()) leavePro(); return true; }
        if (page_ != Page::Projects) { turn(Page::Projects); return true; }
        if (!folder_.empty()) { enter({}); return true; }
        return false;
    }

    /** true = é preciso voltar a desenhar. */
    bool tick(int64_t tMs) {
        const float dt = static_cast<float>(std::max<int64_t>(0, std::min<int64_t>(50, tMs - last_)));
        last_ = tMs;
        now_ = static_cast<int64_t>(std::time(nullptr));
        bool redraw = false;
        if (slide_) {
            slideU_ = static_cast<float>(tMs - slideAt_) / static_cast<float>(kSlideMs);
            if (slideU_ >= 1 || slideU_ < 0) settleSlide();
            redraw = true;
        }
        if (stirred_ && sheet_ == Sheet::None && ptr_ < 0 && !lifting_ && busy_.empty()) { stirred_ = false; cards_.clear(); refresh(); redraw = true; }
        if (sheet_ == Sheet::Album || album_.waiting()) {
            const album::Step s = album_.tick(photos, sheet_ == Sheet::Album);
            if (s == album::Step::Close) sheet_ = Sheet::None;
            if (s == album::Step::Show) sheet_ = Sheet::Album;
            if (s == album::Step::Chosen) taken();
            redraw = s != album::Step::None;
        }
        if (page_ == Page::Settings) {
            redraw = settings_.tick(tMs) || redraw;
            if (const std::string told = settings_.takeTold(); !told.empty()) say(told, tMs);
        }
        if (page_ == Page::Pro) {
            redraw = pro_.tick(tMs) || redraw;
            if (pro_.takeAccountDone()) { settings_.show(settings::Part::Account); turn(Page::Settings); redraw = true; }  // entrou pela Conta: volta lá
        }
        if (!toast_.empty() && tMs >= toastUntil_) { toast_.clear(); redraw = true; }
        if (ptr_ >= 0 && !dragging_ && !held_ && (down_.b == Btn::Card || down_.b == Btn::Folder) && tMs - downT_ >= kLongPressMs) {
            held_ = true;
            if (down_.b == Btn::Card && page_ == Page::Projects) {  // o projeto levanta: ou se leva para uma pasta, ou se larga onde está e vem o menu
                chosen_ = down_.i;
                onFolder_ = carried_ = false;
                lifting_ = true;
                toast_.clear();
            } else openMenu(down_.i, down_.b == Btn::Folder);
            redraw = true;
        }
        if (const float e = edge(); e != 0) {  // com um projeto na mão, a lista anda quando se chega à beira
            const float was = scroll_;
            scroll_ += e * dt * 0.5f * density;
            clampScroll();
            redraw = redraw || scroll_ != was;
        }
        if (ptr_ < 0 && speed_ != 0) {
            const float was = scroll_;
            scroll_ += speed_ * dt;
            clampScroll();
            speed_ *= std::exp(-dt / 260.f);
            if (std::fabs(speed_) < 0.02f * density || (scroll_ == was && dt > 0)) speed_ = 0;
            redraw = true;
        }
        if (copying_.valid() && copying_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const bool ok = !copying_.get().empty();
            busy_.clear();
            say(ok ? tr("Projeto duplicado") : tr("Sem espaço para duplicar"), tMs);
            refresh();
            redraw = true;
        }
        return redraw;
    }

    bool touch(int action, int id, float x, float y, int64_t t) {
        if (page_ == Page::Settings && busy_.empty() && sheet_ == Sheet::None) {
            const settings::End end = settings_.touch(action == app::Down ? 0 : action == app::Move ? 1 : action == app::Up ? 2 : 3, id, x, y, t);
            if (end == settings::End::Kept) {
                if (chooseLook) chooseLook(settings_.choice());
                turn(Page::Projects);
                say(tr("Definições guardadas"), t);
            } else if (end == settings::End::Left) settle();
            else if (end == settings::End::Asked) {  // a Conta pede para entrar, criar conta ou ver o Pro: ao sair dali volta-se às Definições
                const settings::Want w = settings_.takeWant();
                if (w == settings::Want::Pro) offer(0);
                else if (w == settings::Want::Name && pro_.account) { write(Btn::Settings, pro_.account->person()); field_.limit = pro::kNameLetters; }
                else if (w == settings::Want::Photo && !photos) say(tr("Só no telemóvel"), t);
                else if (w == settings::Want::Photo) {  // a foto do perfil: a galeria do telemóvel, só imagens, e depois o recorte
                    facing_ = true;
                    const album::Step st = album_.open(photos, true);
                    if (st == album::Step::Show) sheet_ = Sheet::Album;
                    else if (st == album::Step::Chosen) taken();
                    else if (st == album::Step::None && !album_.waiting()) facing_ = false;
                }
                else if (w != settings::Want::None) {
                    behind_ = Page::Settings; then_ = {};
                    pro_.openAccount(w == settings::Want::Google ? counter::Act::Google : w == settings::Want::Join ? counter::Act::Join : counter::Act::Mail);
                    turn(Page::Pro);
                }
            }
            return true;
        }
        if (page_ == Page::Pro && busy_.empty()) {
            if (pro_.touch(action == app::Down ? 0 : action == app::Move ? 1 : action == app::Up ? 2 : 3, id, x, y)) leavePro();
            return true;
        }
        if (action == app::Down) {
            if (ptr_ >= 0) return false;
            if (slide_) settleSlide();
            ptr_ = id; dx_ = lx_ = x; dy_ = ly_ = y; downT_ = lastT_ = t;
            dragging_ = held_ = lifting_ = false;
            stopped_ = speed_ != 0;
            speed_ = 0;
            down_ = busy_.empty() ? hitAt(x, y) : Hit{Btn::Swallow, -1};
            return true;
        }
        if (id != ptr_ && action != app::Cancel) return false;
        if (action == app::Move) {
            if (held_) {
                lx_ = x; ly_ = y;
                if (lifting_ && !carried_) carried_ = std::hypot(x - dx_, y - dy_) > 10 * density;
                return lifting_ && carried_;
            }
            if (!dragging_ && !held_ && ((sheet_ == Sheet::None && page_ != Page::New) || sheet_ == Sheet::Album || sheet_ == Sheet::Move) && busy_.empty() && std::hypot(x - dx_, y - dy_) > 8 * density) { dragging_ = true; ly_ = y; lastT_ = t; }
            if (!dragging_) return false;
            if (sheet_ == Sheet::Album) { if ((down_.b == Btn::Photo || down_ == Hit{Btn::Album, static_cast<int>(album::Part::Area)})) album_.pan(photos, albumBox(), ly_ - y); ly_ = y; return true; }
            if (sheet_ == Sheet::Move) { placeAt_ = placeScroll(placeScroll(placeAt_) + ly_ - y); ly_ = y; return true; }
            const float dy = y - ly_, dt = static_cast<float>(t - lastT_);
            const float was = scroll_;
            scroll_ -= dy;
            clampScroll();
            if (dt > 0) speed_ = speed_ * 0.6f - 0.4f * dy / dt;
            if (scroll_ == was) speed_ = 0;
            ly_ = y; lastT_ = t;
            return scroll_ != was;
        }
        if (action == app::Cancel) { release(); speed_ = 0; return true; }
        lx_ = x;
        if (lifting_) {
            ly_ = y;
            if (carried_) drop(t); else openMenu(chosen_);
            release();
            return true;
        }
        if (dragging_) {
            if (t - lastT_ > 60) speed_ = 0;  // parou antes de levantar
            const float top = 4.f * density;
            speed_ = std::max(-top, std::min(top, speed_));
            release();
            return true;
        }
        const bool same = !held_ && !(stopped_ && down_.b != Btn::New) && hitAt(x, y) == down_;
        const Hit h = down_;
        release();
        if (same) tap(h, t);
        return true;
    }

    void draw(uint8_t* dst, int stride) {
        if (w_ < 1) return;
        if (!slide_) { paint(dst, stride); return; }
        if (come_.empty()) { come_.resize(static_cast<size_t>(w_) * h_ * 4); paint(come_.data(), w_ * 4); }
        const float u = std::max(0.f, std::min(1.f, slideU_)), k = 1.f - (1.f - u) * (1.f - u) * (1.f - u);
        // a página nova entra por cima da antiga, que se afasta mais devagar; só se copiam linhas
        const int left = static_cast<int>(rail()), edge = static_cast<int>(std::lround(static_cast<float>(h_) * (1.f - k))), back = static_cast<int>(std::lround(static_cast<float>(h_) * 0.3f * k)), soft = std::max(1, static_cast<int>(dp(16)));
        for (int y = 0; y < h_; ++y) {
            const int line = slide_ > 0 ? y : h_ - 1 - y, gap = edge - line;  // quanto falta para a beira da página nova
            const bool fresh = gap <= 0;
            const int at = std::min(h_ - 1, fresh ? -gap : line + back), row = slide_ > 0 ? at : h_ - 1 - at;
            uint8_t* const to = dst + static_cast<size_t>(y) * stride;
            std::memcpy(to + left * 4, (fresh ? come_ : was_).data() + (static_cast<size_t>(row) * w_ + left) * 4, static_cast<size_t>(w_ - left) * 4);
            if (!fresh && gap < soft) {  // a sombra da beira
                const int dim = 256 - 110 * (soft - gap) / soft;
                for (int x = left; x < w_; ++x) for (int c = 0; c < 3; ++c) to[x * 4 + c] = static_cast<uint8_t>(to[x * 4 + c] * dim >> 8);
            }
        }
        Painter g(dst, stride, w_, h_, &masks_);
        drawRail(g, k);
    }
    /** A página, parada. */
    void paint(uint8_t* dst, int stride) {
        fill(dst, stride, w_, h_, theme::kBack);
        Painter g(dst, stride, w_, h_, &masks_);
        if (page_ == Page::New) drawNew(g);
        else if (page_ == Page::Settings) settings_.draw(g);
        else if (page_ == Page::Learn) drawLearn(g);
        else if (page_ == Page::Pro) pro_.draw(g);
        else { drawGrid(g, dst, stride); drawRail(g, 1); }
        drawSheet(g);
        if (!busy_.empty()) {
            shade(g);
            const float ts = dp(15), tw = font_.width(busy_, ts) + dp(48);
            const Box b{(w_ - tw) * 0.5f, h_ * 0.5f - dp(28), tw, dp(56)};
            panel(g, b);
            middle(g, busy_, b, ts, theme::kStrong);
        }
        if (!toast_.empty()) {
            const float ts = dp(12), tw = font_.width(toast_, ts) + dp(28);
            const Box b{(w_ - tw) * 0.5f, h_ - dp(46), tw, dp(32)};
            g.rrect(b, dp(theme::kPanel), theme::kBar);
            middle(g, toast_, b, ts, theme::kInk);
        }
    }

    /** Onde está um comando (para os testes). */
    Box boxOf(Btn b, int i = -1) const {
        for (const Zone& z : zones()) if (z.hit.b == b && (i < 0 || z.hit.i == i)) return z.box;
        return {};
    }

private:
    static constexpr uint32_t kRed = 0xFFD9534Fu;
    static constexpr const char* kBinIcon = "M6 19c0 1.1.9 2 2 2h8c1.1 0 2-.9 2-2V7H6v12zM19 4h-3.5l-1-1h-5l-1 1H5v2h14V4z";
    static constexpr const char* kGearIcon = "M19.14 12.94c.04-.3.06-.61.06-.94 0-.32-.02-.64-.07-.94l2.03-1.58c.18-.14.23-.41.12-.61l-1.92-3.32c-.12-.22-.37-.29-.59-.22l-2.39.96c-.5-.38-1.03-.7-1.62-.94l-.36-2.54c-.04-.24-.24-.41-.48-.41h-3.84c-.24 0-.43.17-.47.41l-.36 2.54c-.59.24-1.13.57-1.62.94l-2.39-.96c-.22-.08-.47 0-.59.22L2.74 8.87c-.12.21-.08.47.12.61l2.03 1.58c-.05.3-.09.63-.09.94s.02.64.07.94l-2.03 1.58c-.18.14-.23.41-.12.61l1.92 3.32c.12.22.37.29.59.22l2.39-.96c.5.38 1.03.7 1.62.94l.36 2.54c.05.24.24.41.48.41h3.84c.24 0 .44-.17.47-.41l.36-2.54c.59-.24 1.13-.56 1.62-.94l2.39.96c.22.08.47 0 .59-.22l1.92-3.32c.12-.22.07-.47-.12-.61l-2.01-1.58zM12 15.6c-1.98 0-3.6-1.62-3.6-3.6s1.62-3.6 3.6-3.6 3.6 1.62 3.6 3.6-1.62 3.6-3.6 3.6z";
    static constexpr const char* kLearnIcon = "M5 13.18v4L12 21l7-3.82v-4L12 17l-7-3.82zM12 3L1 9l11 6 9-4.91V17h2V9L12 3z";
    static constexpr const char* kBackIcon = "M20 11H7.83l5.59-5.59L12 4l-8 8 8 8 1.41-1.41L7.83 13H20v-2z";

    struct Zone { Box box; Hit hit; };

    float dp(float v) const { return v * density; }
    void release() { ptr_ = -1; down_ = Hit{}; dragging_ = lifting_ = false; }

    // ---------- medidas ----------

    /** A coluna dos setores, à esquerda: só nas listas. */
    float rail() const { return page_ == Page::Projects || page_ == Page::Bin ? dp(84) : 0.f; }
    Box topBar() const { return Box{rail(), 0, static_cast<float>(w_) - rail(), dp(54)}; }
    // em baixo na coluna: aprender e as definições
    Box settingsButton() const { return Box{dp(18), static_cast<float>(h_) - dp(54), dp(48), dp(44)}; }
    Box learnButton() const { return Box{dp(18), static_cast<float>(h_) - dp(100), dp(48), dp(44)}; }
    Box proButton() const { return Box{dp(18), static_cast<float>(h_) - dp(146), dp(48), dp(44)}; }
    /** Os setores da app, em cima na coluna. */
    Box sectorBox(int i) const { const float t = std::min(dp(68), (static_cast<float>(h_) - dp(pro_.account ? 162 : 116)) / kSectors); return Box{dp(8), dp(8) + static_cast<float>(i) * t, dp(68), t - dp(4)}; }
    // à direita, do canto para dentro: criar, importar, uma pasta nova e os apagados
    Box newButton() const { return Box{w_ - dp(16 + 138), dp(10), dp(138), dp(34)}; }
    Box importButton() const { return Box{newButton().x - dp(10 + 108), dp(10), dp(108), dp(34)}; }
    Box folderButton() const { return Box{(bare() ? static_cast<float>(w_) - dp(4) : sector_ != Sector::Motion ? newButton().x : importButton().x) - dp(8 + 36), dp(9), dp(36), dp(36)}; }
    Box binButton() const { const Box f = folderButton(); return Box{folder_.empty() ? f.x - dp(2 + 36) : f.x, f.y, f.w, f.h}; }
    int columns() const { return std::max(1, static_cast<int>((topBar().w - dp(32) + dp(12)) / dp(176 + 12))); }
    float cardW() const { return std::floor((topBar().w - dp(32) - static_cast<float>(columns() - 1) * dp(12)) / static_cast<float>(columns())); }
    float coverH() const { return std::floor(cardW() * 9.f / 16.f); }
    float cardH() const { return coverH() + dp(46); }
    Box folderBox(int i) const { return cell(i); }
    Box cardBox(int i) const { return cell(static_cast<int>(folders_.size()) + i); }  // as pastas vêm primeiro
    /** O lugar [i] da grelha, já com a lista deslizada. */
    Box cell(int i) const {
        const int c = columns();
        return Box{std::floor(rail() + dp(16) + static_cast<float>(i % c) * (cardW() + dp(12))),
                   std::floor(topBar().h + dp(4) + static_cast<float>(i / c) * (cardH() + dp(12)) - scroll_), cardW(), cardH()};
    }
    Box moreBox(const Box& b) const { return Box{b.x + b.w - dp(34), b.y + coverH(), dp(34), dp(46)}; }
    // os tutoriais
    /** As lições do setor onde se está: as do Studio veem-se nos dois que o usam. */
    std::vector<int> lessons() const {
        std::vector<int> v;
        const auto& all = learn::lessons();
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            const learn::Paper p = all[static_cast<size_t>(i)].paper;
            const bool solid = learn::solid(p), film = p == learn::Paper::Film || p == learn::Paper::Edit || p == learn::Paper::Voiced || p == learn::Paper::Room;
            const bool photo = p == learn::Paper::Photo;
            if (sector_ == Sector::Solid ? solid : sector_ == Sector::Cut ? film : sector_ == Sector::Photo ? photo : !solid && !photo) v.push_back(i);
        }
        return v;
    }
    int lessonCount() const { return static_cast<int>(lessons().size()); }
    int lessonColumns() const { return std::max(1, static_cast<int>((w_ - dp(32) + dp(10)) / dp(240 + 10))); }
    Box lessonBox(int i) const {
        const int c = lessonColumns();
        const float w = std::floor((w_ - dp(32) - static_cast<float>(c - 1) * dp(10)) / static_cast<float>(c));
        return Box{std::floor(dp(16) + static_cast<float>(i % c) * (w + dp(10))), std::floor(topBar().h + dp(4) + static_cast<float>(i / c) * dp(60 + 10) - scroll_), w, dp(60)};
    }
    void clampScroll() {
        if (page_ == Page::Learn) {
            const float all = topBar().h + dp(4) + static_cast<float>((lessonCount() + lessonColumns() - 1) / lessonColumns()) * dp(70) + dp(6);
            scroll_ = std::max(0.f, std::min(scroll_, all - static_cast<float>(h_)));
            return;
        }
        const int rows = (static_cast<int>(list_.size() + folders_.size()) + columns() - 1) / columns();
        const float all = topBar().h + dp(4) + static_cast<float>(rows) * (cardH() + dp(12)) + dp(6);
        scroll_ = std::max(0.f, std::min(scroll_, all - static_cast<float>(h_)));
    }

    // o menu de um cartão
    std::vector<const char*> items() const {
        if (page_ == Page::Bin) return {tr("Recuperar"), tr("Apagar para sempre")};
        if (onFolder_) return {tr("Abrir"), tr("Mudar o nome"), tr("Apagar a pasta")};
        return {tr("Abrir"), tr("Mudar o nome"), tr("Duplicar"), tr("Mudar de pasta"), tr("Exportar"), tr("Apagar")};
    }
    Box menuBox() const {
        const Box c = onFolder_ ? folderBox(chosen_) : cardBox(chosen_);
        const float w = dp(176), h = dp(8 + 9) + static_cast<float>(items().size()) * dp(36);
        const float x = std::max(dp(8), std::min(c.x + c.w - w, w_ - w - dp(8)));
        float y = c.y + coverH() - h + dp(10);
        y = std::max(topBar().h, std::min(y, h_ - h - dp(8)));
        return Box{x, y, w, h};
    }
    Box itemBox(int i) const {
        const Box m = menuBox();
        return Box{m.x + dp(4), m.y + dp(4) + static_cast<float>(i) * dp(36) + (i + 1 == static_cast<int>(items().size()) ? dp(9) : 0.f), m.w - dp(8), dp(36)};
    }

    Box albumBox() const { return album_.sheet(0, 0, static_cast<float>(w_), static_cast<float>(h_), sheet_ == Sheet::Zip); }
    Box fromBox() const { return Box{std::round((w_ - dp(216)) * 0.5f), std::round((h_ - dp(84)) * 0.5f), dp(216), dp(84)}; }
    Box fromItem(int i) const { const Box m = fromBox(); return Box{m.x + dp(4), m.y + dp(4) + static_cast<float>(i) * dp(38), m.w - dp(8), dp(38)}; }
    // mudar de pasta: uma nova, fora de todas (se está numa), e as que há
    struct Place { std::string id, name; const char* icon; };
    std::vector<Place> places() const {
        std::vector<Place> v{{"+", tr("Nova pasta"), ui::path::kAdd}};
        if (!folder_.empty()) v.push_back({"", tr("Fora das pastas"), kBackIcon});
        for (const shelf::Folder& f : all_) if (f.id != folder_) v.push_back({f.id, f.name, ui::path::kFolder});
        return v;
    }
    Box moveBox() const {
        const float w = dp(236), h = std::min(h_ - dp(24), dp(8) + static_cast<float>(places().size()) * dp(38));
        return Box{std::round((w_ - w) * 0.5f), std::round((h_ - h) * 0.5f), w, h};
    }
    float placeScroll(float v) const { return std::max(0.f, std::min(v, dp(8) + static_cast<float>(places().size()) * dp(38) - moveBox().h)); }
    Box placeBox(int i) const { const Box m = moveBox(); return Box{m.x + dp(4), m.y + dp(4) + static_cast<float>(i) * dp(38) - placeScroll(placeAt_), m.w - dp(8), dp(38)}; }
    Box askBox() const { return Box{(w_ - dp(340)) * 0.5f, (h_ - dp(126)) * 0.5f, dp(340), dp(126)}; }
    Box noBox() const { const Box a = askBox(); return Box{a.x + dp(14), a.y + a.h - dp(50), (a.w - dp(38)) * 0.5f, dp(36)}; }
    Box yesBox() const { const Box n = noBox(); return Box{n.x + n.w + dp(10), n.y, n.w, n.h}; }

    bool digits() const { return writing_ == Btn::Width || writing_ == Btn::Height || writing_ == Btn::OwnRate; }
    /** Encostado em cima: em baixo está o teclado. */
    Box writeBox() const {
        const float w = std::min(w_ - dp(12), dp(digits() ? 260 : 380));
        return Box{std::round((w_ - w) * 0.5f), dp(8), w, dp(28 + 34 + 10 + 34 + 10)};
    }
    Box dropBox() const { const Box m = writeBox(); return Box{m.x + dp(8), m.y + m.h - dp(44), (m.w - dp(24)) * 0.5f, dp(34)}; }
    Box keepBox() const { const Box d = dropBox(); return Box{d.x + d.w + dp(8), d.y, d.w, d.h}; }
    Box fieldBox() const { const Box m = writeBox(); return Box{m.x + dp(8), m.y + dp(28), m.w - dp(16), dp(34)}; }


    // projeto novo
    Box createButton() const { return Box{w_ - dp(16 + 110), dp(10), dp(110), dp(34)}; }
    Box backButton() const { return Box{rail() + dp(10), dp(9), dp(36), dp(36)}; }
    // à esquerda, a folha tal como vai ficar; à direita, uma linha por escolha: o nome dela e, alinhadas, as opções
    static constexpr float kLabel = 104.f, kLine = 36.f, kShapes = 64.f;
    Box previewBox() const { return Box{dp(16), dp(62), std::floor(static_cast<float>(w_) * 0.33f), lineBox(4).y + dp(kLine) - dp(62)}; }
    /** As linhas: nome, modo, formato, folha, velocidade. */
    Box lineBox(int row) const {
        const float gap = std::max(dp(4), std::min(dp(18), (static_cast<float>(h_) - dp(62 + 16) - dp(4 * kLine + kShapes)) / 4.f));
        const float x = std::floor(dp(16) + std::floor(static_cast<float>(w_) * 0.33f) + dp(20 + kLabel));
        return Box{x, std::floor(dp(62) + static_cast<float>(row) * (dp(kLine) + gap) + (row > 2 ? dp(kShapes - kLine) : 0.f)), static_cast<float>(w_) - dp(16) - x, dp(row == 2 ? kShapes : kLine)};
    }
    static Box partOf(const Box& line, int i, int many) { const float w = line.w / static_cast<float>(many); return Box{line.x + static_cast<float>(i) * w, line.y, w, line.h}; }
    Box nameBox() const { return lineBox(0); }
    Box modeBox(int i) const { return partOf(lineBox(1), i, 2); }
    Box formatBox(int i) const { return partOf(lineBox(2), i, kFormatCount); }
    Box paperBox(int i) const { return partOf(lineBox(3), i, field::kPapers); }
    Box rateBox(int i) const { return partOf(lineBox(4), i, kRateCount + 1); }
    // à medida: a largura e a altura escrevem-se por baixo da folha
    Box widthBox() const { const Box p = previewBox(); return Box{p.x + p.w * 0.5f - dp(12 + 84), p.y + p.h - dp(46), dp(84), dp(34)}; }
    Box heightBox() const { const Box p = previewBox(); return Box{p.x + p.w * 0.5f + dp(12), p.y + p.h - dp(46), dp(84), dp(34)}; }
    int sheetW() const { return format_ == kCustom ? customW_ : kFormats[format_].w; }
    int sheetH() const { return format_ == kCustom ? customH_ : kFormats[format_].h; }

    std::vector<Zone> zones() const {
        std::vector<Zone> z;
        const Box all{0, 0, static_cast<float>(w_), static_cast<float>(h_)};
        auto add = [&](const Box& b, Btn k, int i = -1) { z.push_back({b, Hit{k, i}}); };
        if (page_ == Page::New) {
            add(backButton(), Btn::Back);
            add(createButton(), Btn::Create);
            for (int i = 0; i < kFormatCount; ++i) add(formatBox(i), Btn::Format, i);
            add(nameBox(), Btn::Name);
            if (format_ == kCustom) { add(widthBox(), Btn::Width); add(heightBox(), Btn::Height); }
            for (int i = 0; i < field::kPapers; ++i) add(paperBox(i), Btn::Paper, i);
            for (int i = 0; i < kRateCount; ++i) add(rateBox(i), Btn::Rate, i);
            add(rateBox(kRateCount), Btn::OwnRate);
            for (int i = 0; i < 2; ++i) add(modeBox(i), Btn::Mode, i);
        } else if (page_ == Page::Pro) {
            return z;  // trata dos dedos sozinho
        } else if (page_ == Page::Learn) {
            const std::vector<int> these = lessons();
            for (int i = 0; i < static_cast<int>(these.size()); ++i) if (const Box b = lessonBox(i); b.y < h_ && b.y + b.h > topBar().h) add(b, Btn::Lesson, these[static_cast<size_t>(i)]);
            add(topBar(), Btn::Swallow);
            add(backButton(), Btn::Back);
        } else {
            for (int i = 0; i < static_cast<int>(list_.size()); ++i) {
                const Box b = cardBox(i);
                if (b.y > h_ || b.y + b.h < topBar().h) continue;
                add(b, Btn::Card, i);
                add(moreBox(b), Btn::More, i);
            }
            for (int i = 0; i < static_cast<int>(folders_.size()); ++i) {
                const Box b = folderBox(i);
                if (b.y > h_ || b.y + b.h < topBar().h) continue;
                add(b, Btn::Folder, i);
                add(moreBox(b), Btn::FolderMore, i);
            }
            add(topBar(), Btn::Swallow);
            if (page_ == Page::Bin || !folder_.empty()) add(backButton(), Btn::Back);
            else add(folderButton(), Btn::NewFolder);
            if (page_ == Page::Bin && !bare()) add(newButton(), Btn::Empty);
            if (page_ != Page::Bin) {
                if (!bare()) add(newButton(), Btn::New);
                if (sector_ == Sector::Motion) add(bare() ? secondButton() : importButton(), Btn::Import);
                if (binned_) add(binButton(), Btn::Bin);
                if (bare()) add(firstButton(), Btn::New);
            }
            add(Box{0, 0, rail(), static_cast<float>(h_)}, Btn::Swallow);
            for (int i = 0; i < kSectors; ++i) add(sectorBox(i), Btn::Sector, i);
            add(settingsButton(), Btn::Settings);
            add(learnButton(), Btn::Learn);
            if (pro_.account) add(proButton(), Btn::Pro);
        }
        if (sheet_ != Sheet::None) {
            add(all, Btn::No);  // tocar fora fecha
            if (sheet_ == Sheet::Menu) {
                add(menuBox(), Btn::Swallow);
                for (int i = 0; i < static_cast<int>(items().size()); ++i) add(itemBox(i), Btn::Item, i);
            } else if (sheet_ == Sheet::Move) {
                const Box m = moveBox();
                add(m, Btn::Swallow);
                for (int i = 0; i < static_cast<int>(places().size()); ++i) {
                    Box b = placeBox(i);
                    const float top = std::max(b.y, m.y), end = std::min(b.y + b.h, m.y + m.h);
                    if (end > top) add(Box{b.x, top, b.w, end - top}, Btn::Place, i);
                }
            } else if (sheet_ == Sheet::Album) {
                add(albumBox(), Btn::Swallow);
                album_.zones(photos, albumBox(), [&](const Box& b, album::Part p, int k) { add(b, p == album::Part::Pick ? Btn::Photo : Btn::Album, p == album::Part::Pick ? k : static_cast<int>(p)); });
            } else if (sheet_ == Sheet::From) {
                add(fromBox(), Btn::Swallow);
                for (int i = 0; i < 2; ++i) add(fromItem(i), Btn::From, i);
            } else if (sheet_ == Sheet::Zip) {
                add(albumBox(), Btn::Swallow);
                add(album_.filesBox(albumBox()), Btn::Files);
            } else if (sheet_ == Sheet::Write) {
                add(writeBox(), Btn::Swallow);
                add(fieldBox(), Btn::Field);
                if (!field_.text.empty()) add(typing::Field::clearBox(fieldBox(), density), Btn::Clear);
                add(dropBox(), Btn::No);
                add(keepBox(), Btn::Yes);
            } else {
                add(askBox(), Btn::Swallow);
                add(noBox(), Btn::No);
                add(yesBox(), Btn::Yes);
            }
        }
        return z;
    }
    Hit hitAt(float x, float y) const {
        Hit h;
        for (const Zone& z : zones()) if (z.box.has(x, y)) h = z.hit;
        return h;
    }

    // ---------- gestos ----------

    bool known(const std::string& id) const { return std::any_of(all_.begin(), all_.end(), [&](const shelf::Folder& f) { return f.id == id; }); }
    bool bare() const { return list_.empty() && folders_.empty(); }
    /** Entra numa pasta, ou sai dela (vazio). */
    void enter(const std::string& id) {
        if (folder_.empty()) outside_ = scroll_;
        folder_ = id;
        turn(Page::Projects);
        if (folder_.empty()) { scroll_ = outside_; clampScroll(); }
    }
    bool locked(pro::Tool f) { if (pro::may()) return false; offer(f); return true; }
    void leavePro() { turn(behind_); if (then_.kind != Want::None) want_ = std::exchange(then_, Want{}); }
    void turn(Page p) { if (parting && p != page_) parting(); page_ = p; sheet_ = Sheet::None; scroll_ = speed_ = 0; cards_.clear(); refresh(); }
    void openMenu(int i, bool onFolder = false) {
        if (i < 0 || i >= static_cast<int>(onFolder ? folders_.size() : list_.size())) return;
        chosen_ = i;
        onFolder_ = onFolder;
        sheet_ = Sheet::Menu;
    }
    const shelf::Folder& group() const { return folders_[static_cast<size_t>(chosen_)].is; }

    // ---------- arrumar em pastas ----------

    /** Com um projeto na mão perto da beira de cima ou de baixo: para que lado a lista anda. */
    float edge() const {
        if (!lifting_ || !carried_) return 0;
        const float top = topBar().h, up = top + dp(34) - ly_, down = ly_ - (h_ - dp(34));
        if (up > 0 && ly_ > top && scroll_ > 0) return -std::min(1.f, up / dp(34));
        return down > 0 ? std::min(1.f, down / dp(34)) : 0;
    }
    /** O que está por baixo do projeto que se leva: uma pasta, outro projeto (faz-se uma pasta com os dois) ou, dentro de uma pasta, a barra de cima. */
    Hit under() const {
        if (!carried_) return {};
        if (ly_ < topBar().h) return folder_.empty() ? Hit{} : Hit{Btn::Back, -1};
        for (int i = 0; i < static_cast<int>(folders_.size()); ++i) if (folderBox(i).has(lx_, ly_)) return Hit{Btn::Folder, i};
        if (folder_.empty()) for (int i = 0; i < static_cast<int>(list_.size()); ++i) if (i != chosen_ && cardBox(i).has(lx_, ly_)) return Hit{Btn::Card, i};
        return {};
    }
    void drop(int64_t t) {
        const Hit h = under();
        if (h.b == Btn::Folder) place({chosen().id}, folders_[static_cast<size_t>(h.i)].is.id, t);
        else if (h.b == Btn::Back) place({chosen().id}, {}, t);
        else if (h.b == Btn::Card) newFolder({chosen().id, list_[static_cast<size_t>(h.i)].id});
    }
    /** Pergunta o nome de uma pasta nova; estes projetos vão para ela. */
    void newFolder(std::vector<std::string> with) {
        with_ = std::move(with);
        write(Btn::NewFolder, shelf_.freeFolder());
    }
    void place(const std::vector<std::string>& what, const std::string& to, int64_t t) {
        bool ok = true;
        for (const std::string& id : what) ok = shelf_.put(id, to) && ok;
        refresh();
        std::string name;
        for (const shelf::Folder& f : all_) if (f.id == to) name = f.name;
        say(!ok ? tr("Não foi possível mudar de pasta") : to.empty() ? tr("Fora das pastas") : lang::with(tr("Está em “%”"), {name}), t);
    }
    uint64_t heap() const { uint64_t n = 0; for (const shelf::Card& c : list_) n += c.bytes; return n; }
    const shelf::Card& chosen() const { return list_[static_cast<size_t>(chosen_)]; }

    void finish() {
        sheet_ = Sheet::None;
        const std::string v = field_.value();
        if (writing_ == Btn::OwnRate) {
            if (!v.empty()) rate_ = std::max(1, std::min(kMostRate, std::atoi(v.c_str())));
        } else if (digits()) {
            const int n = std::max(shelf::kMinSide, std::min(shelf::kMaxSide, std::atoi(v.c_str())));
            if (!v.empty()) (writing_ == Btn::Width ? customW_ : customH_) = n;
        } else if (writing_ == Btn::Settings) {  // o nome da conta, nas Definições
            if (pro_.account && !v.empty() && v != pro_.account->person()) { if (!pro_.account->rename(v)) say(counter::Counter::words(pro_.account->take()), last_); }
        } else if (page_ == Page::New) {
            if (!v.empty()) name_ = v;
        } else if (writing_ == Btn::NewFolder) {
            const std::string id = shelf_.makeFolder(v.empty() ? shelf_.freeFolder() : v);
            const std::vector<std::string> with = std::move(with_);
            with_.clear();
            if (id.empty()) say(tr("Não foi possível criar a pasta"), last_);
            else if (!with.empty()) place(with, id, last_);
            else { refresh(); say(tr("Pasta criada: segura num projeto e arrasta-o para ela"), last_, 4000); }
        } else if (writing_ == Btn::Folder) {
            if (v.empty() || v == group().name) return;
            say(shelf_.renameFolder(group().id, v) ? tr("Nome mudado") : tr("Não foi possível mudar o nome"), last_);
            refresh();
        } else if (!v.empty() && v != chosen().name) {
            const bool ok = shelf_.rename(chosen().id, v);
            say(ok ? tr("Nome mudado") : tr("Não foi possível mudar o nome"), last_);
            cards_.clear();
            refresh();
        }
    }
    void write(Btn what, const std::string& text) {
        writing_ = what;
        field_.digits = digits();
        field_.limit = digits() ? 4 : 40;
        field_.set(text);
        sheet_ = Sheet::Write;
    }

    void tap(const Hit& h, int64_t t) {
        touched_ = boxOf(h.b, h.i);
        onCard_ = h.b == Btn::Card;
        if (onCard_) touched_.h = coverH();
        switch (h.b) {
            case Btn::Card:
                if (page_ == Page::Bin) openMenu(h.i);
                else open(h.i);
                break;
            case Btn::More: openMenu(h.i); break;
            case Btn::Folder: { const std::string id = folders_[static_cast<size_t>(h.i)].is.id; enter(id); break; }
            case Btn::FolderMore: openMenu(h.i, true); break;
            case Btn::NewFolder: newFolder({}); break;
            case Btn::Place: {
                const std::string to = places()[static_cast<size_t>(h.i)].id, id = chosen().id;
                sheet_ = Sheet::None;
                if (to == "+") newFolder({id}); else place({id}, to, t);
                break;
            }
            case Btn::Sector: go(static_cast<Sector>(h.i)); break;
            case Btn::New:
                if (paid(sector_) && locked(sector_ == Sector::Solid ? pro::Solid : pro::Video)) break;
                if (sector_ == Sector::Solid) {  // uma cena 3D não tem nada para escolher: abre-se logo
                    want_ = Want{Want::Create, {}, shelf_.freeName(tr("Cena 3D")), 0, 0, 0};
                    want_.solid = true;
                    break;
                }
                if (sector_ == Sector::Cut || sector_ == Sector::Photo) {  // um vídeo novo começa por se escolherem os vídeos, e uma foto pela foto: o resto muda-se lá dentro
                    if (!photos) { say(tr("Só no telemóvel"), t); break; }
                    filming_ = true;
                    if (album_.open(photos, false, sector_ == Sector::Photo) == album::Step::Show) sheet_ = Sheet::Album;
                    break;
                }
                name_ = shelf_.freeName();
                turn(Page::New);
                break;
            case Btn::Import:
                if (!photos) { say(tr("Só no telemóvel"), t); break; }
                sheet_ = Sheet::From;
                break;
            case Btn::From: filming_ = false; sheet_ = h.i ? Sheet::Zip : album_.open(photos) == album::Step::Show ? Sheet::Album : Sheet::None; break;
            case Btn::Photo: if (album_.tap(photos, h.i) == album::Step::Chosen) taken(); break;
            case Btn::Album: part(static_cast<album::Part>(h.i)); break;
            case Btn::Files: photos->browse(); break;
            case Btn::Learn: turn(Page::Learn); break;
            case Btn::Pro: offer(0); break;
            case Btn::Lesson: want_ = Want{Want::Learn, {}, {}, 0, 0, 0}; want_.lesson = h.i; break;
            case Btn::Bin: turn(Page::Bin); break;
            case Btn::Empty: sheet_ = Sheet::Empty; break;
            case Btn::Settings:
                settings_.account = pro_.account;
                settings_.google = static_cast<bool>(pro_.outside);
                settings_.open(chosenLook ? chosenLook() : settings::Choice{});
                turn(Page::Settings);
                break;
            case Btn::Back: if (page_ == Page::Projects) enter({}); else turn(Page::Projects); break;
            case Btn::No: sheet_ = Sheet::None; break;
            case Btn::Item: choose(h.i, t); break;
            case Btn::Clear: field_.clear(); break;
            case Btn::Field: ++field_.serial; break;
            case Btn::Yes: {
                if (sheet_ == Sheet::Write) { finish(); break; }
                if (sheet_ == Sheet::Break) {
                    say(shelf_.dropFolder(group().id) ? tr("Pasta apagada; os projetos continuam cá") : tr("Não foi possível apagar a pasta"), t);
                    sheet_ = Sheet::None;
                    refresh();
                    break;
                }
                if (sheet_ == Sheet::Empty) {
                    bool all = true;
                    for (const shelf::Card& c : list_) all = shelf_.destroy(c.id) && all;
                    say(all ? tr("Apagado para sempre") : tr("Não foi possível apagar"), t);
                    sheet_ = Sheet::None;
                    if (all) turn(Page::Projects); else refresh();
                    break;
                }
                const std::string id = chosen().id;
                const bool gone = sheet_ == Sheet::Discard ? shelf_.discard(id) : shelf_.destroy(id);
                say(!gone ? tr("Não foi possível apagar") : sheet_ == Sheet::Discard ? tr("Está nos apagados durante 30 dias") : tr("Apagado para sempre"), t);
                sheet_ = Sheet::None;
                refresh();
                break;
            }
            case Btn::Format: format_ = h.i; break;
            case Btn::Paper: paper_ = h.i; break;
            case Btn::Rate: rate_ = kRates[h.i]; break;
            case Btn::Mode: if (h.i != 1 || !locked(pro::Bones)) puppet_ = h.i == 1; break;
            case Btn::Name: write(Btn::Name, name_); break;
            case Btn::OwnRate: write(Btn::OwnRate, std::to_string(rate_)); break;
            case Btn::Width: write(Btn::Width, std::to_string(customW_)); break;
            case Btn::Height: write(Btn::Height, std::to_string(customH_)); break;
            case Btn::Create:
                want_ = Want{Want::Create, {}, name_, sheetW(), sheetH(), rate_, paper_};
                want_.puppet = puppet_ && sector_ == Sector::Motion && pro::may();
                break;
            default: break;
        }
    }
    void open(int i) {
        const shelf::Card& c = list_[static_cast<size_t>(i)];
        want_ = Want{Want::Open, c.id, c.name, 0, 0, 0};
        want_.solid = c.solid;
        want_.cut = c.cut;
        want_.photo = c.photo;
    }
    /** Um dos botões da galeria. */
    void part(album::Part p) {
        switch (p) {
            case album::Part::Ask: photos->ask(); break;
            case album::Part::Done: taken(); break;
            default: break;
        }
    }
    /** Já se escolheu na galeria: vai para um projeto novo. */
    void taken() {
        sheet_ = Sheet::None;
        if (std::exchange(facing_, false)) {  // era para a foto do perfil: a primeira que se escolheu vai para o recorte
            media::Loaded l;
            if (!album_.chosen.empty() && photos && photos->read(album_.chosen[0].id, &l.file) && l.open()) settings_.crop(std::move(l.img));
            else say(tr("Não foi possível abrir a imagem"), last_);
            return;
        }
        if (std::exchange(filming_, false)) {
            haul_ = {album_.films, album_.chosen, sector_ == Sector::Photo};
            if (haul_.empty()) return;
            seek_ = [from = photos, h = haul_]() -> std::shared_ptr<media::Reel> {  // a medida é a do primeiro que se consiga abrir
                for (const media::Entry& e : h.films) if (auto r = from->video(e); r && r->w > 0) return r;
                return h.images.empty() ? nullptr : album::Picked::open(from, h.images);
            };
            return;
        }
        if (album_.filmed) seek_ = [from = photos, film = album_.film] { return from->video(film); };
        else seek_ = [from = photos, what = album_.chosen] { return album::Picked::open(from, what); };
    }
    void choose(int item, int64_t t) {
        sheet_ = Sheet::None;
        if (page_ == Page::Bin) {
            if (item == 1) { sheet_ = Sheet::Destroy; return; }
            say(shelf_.restore(chosen().id) ? tr("Projeto recuperado") : tr("Não foi possível recuperar"), t);
            if (list_.size() == 1) turn(Page::Projects); else refresh();
            return;
        }
        if (onFolder_) {
            if (item == 0) { const std::string id = group().id; enter(id); }
            else if (item == 1) write(Btn::Folder, group().name);
            else sheet_ = Sheet::Break;
            return;
        }
        if (item == 0) open(chosen_);
        else if (item == 1) write(Btn::Name, chosen().name);
        else if (item == 3) { placeAt_ = 0; if (places().size() > 1) sheet_ = Sheet::Move; else newFolder({chosen().id}); }
        else if (item == 4) { open(chosen_); want_.sharing = true; }
        else if (item == 5) sheet_ = Sheet::Discard;
        else if (!copying_.valid()) {
            const std::string id = chosen().id, name = lang::with(tr("% (cópia)"), {chosen().name});
            busy_ = tr("A duplicar…");
            copying_ = std::async(std::launch::async, [this, id, name]() { return shelf_.duplicate(id, name); });
        }
    }

    // ---------- pintura ----------

    static void fill(uint8_t* dst, int stride, int w, int h, uint32_t argb) {
        const uint8_t px[4] = {static_cast<uint8_t>(argb >> 16), static_cast<uint8_t>(argb >> 8), static_cast<uint8_t>(argb), 255};
        for (int x = 0; x < w; ++x) std::memcpy(dst + x * 4, px, 4);
        for (int y = 1; y < h; ++y) std::memcpy(dst + static_cast<size_t>(y) * stride, dst, static_cast<size_t>(w) * 4);
    }
    void shade(Painter& g) const { g.rrect(Box{0, 0, static_cast<float>(w_), static_cast<float>(h_)}, 0, 0x90101216u); }
    void panel(Painter& g, const Box& b) const { g.rrect(b, dp(theme::kPanel), theme::kBar); }
    void middle(Painter& g, const std::string& s, const Box& b, float size, uint32_t argb) const {
        g.text(font_, s, b.x + (b.w - font_.width(s, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, argb);
    }
    std::string fitted(std::string s, float size, float wide) const {
        if (font_.width(s, size) <= wide) return s;
        while (!s.empty() && font_.width(s + "…", size) > wide) {
            while (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0x80) s.pop_back();
            if (!s.empty()) s.pop_back();
        }
        return s + "…";
    }
    bool pressed(Btn b, int i = -1) const { return ptr_ >= 0 && !dragging_ && down_ == Hit{b, i}; }
    void button(Painter& g, const Box& b, const std::string& text, Btn k, uint32_t color, const char* icon = nullptr) const {
        g.rrect(b, dp(theme::kKey), pressed(k) ? theme::kAccent : color);
        const uint32_t ink = pressed(k) ? theme::kDark : color == theme::kBlue || color == kRed ? theme::kWhite : theme::kStrong;
        const float ts = dp(13), wide = font_.width(text, ts) + (icon ? dp(22) : 0.f), x = b.x + (b.w - wide) * 0.5f;
        if (icon) g.icon(icon, Box{x - dp(2), b.y, dp(18), b.h}, dp(17), ink);
        g.text(font_, text, x + (icon ? dp(20) : 0.f), b.y + b.h * 0.5f + ts * 0.36f, ts, ink);
    }

    /** Um cartão pintado: fica guardado até o projeto, a capa ou o tamanho mudarem. */
    struct Painted { std::string key; int w = 0, h = 0; std::vector<uint8_t> rgba; uint64_t used = 0; };
    const Painted& card(int i) {
        const shelf::Card& c = list_[static_cast<size_t>(i)];
        const bool bin = page_ == Page::Bin;
        const int left = bin ? std::max(0, shelf::kTrashDays - static_cast<int>((now_ - c.deleted) / 86400)) : 0;
        const std::string when = bin ? lang::with(left == 1 ? tr("apaga-se em % dia") : tr("apaga-se em % dias"), left) : shelf::ago(c.touched, now_);
        const bool heavy = bin || c.cut || c.bytes >= kHeavy;  // o que pesa diz quanto ocupa no telemóvel
        const std::string note = heavy ? shelf::weight(c.bytes) + ", " + when : lang::with(c.solid ? c.frames == 1 ? tr("% objeto, %") : tr("% objetos, %") : c.frames == 1 ? tr("% frame, %") : tr("% frames, %"), {std::to_string(c.frames), when});
        const std::string key = c.name + "|" + note;
        Painted& p = cards_[c.id];
        p.used = ++turn_;
        const int w = static_cast<int>(cardW()), h = static_cast<int>(cardH());
        if (p.key == key && p.w == w && p.h == h) return p;
        p.key = key; p.w = w; p.h = h;
        p.rgba.resize(static_cast<size_t>(w) * h * 4);
        fill(p.rgba.data(), w * 4, w, h, theme::kBack);
        Painter g(p.rgba.data(), w * 4, w, h, &cardMasks_);
        const Box all{0, 0, static_cast<float>(w), static_cast<float>(h)}, top{0, 0, all.w, coverH()};
        g.rrect(top, dp(theme::kKey), theme::kPaper);  // só a capa tem caixa: o nome assenta na página
        picture(g, c, bin, top, dp(6));
        label(g, all, c.name, note, dp(3));
        trim();
        return p;
    }
    /** Uma pasta: as capas dos primeiros quatro projetos. */
    const Painted& group(int i) {
        const Group& f = folders_[static_cast<size_t>(i)];
        const std::string note = f.count == 0 ? tr("vazia") : lang::with(f.count == 1 ? tr("% projeto") : tr("% projetos"), f.count);
        std::string key = f.is.name + "|" + note;
        for (const shelf::Card& c : f.first) key += "|" + c.id + ":" + std::to_string(c.order);
        Painted& p = cards_["pasta " + f.is.id];
        p.used = ++turn_;
        const int w = static_cast<int>(cardW()), h = static_cast<int>(cardH());
        if (p.key == key && p.w == w && p.h == h) return p;
        p.key = key; p.w = w; p.h = h;
        p.rgba.resize(static_cast<size_t>(w) * h * 4);
        fill(p.rgba.data(), w * 4, w, h, theme::kBack);
        Painter g(p.rgba.data(), w * 4, w, h, &cardMasks_);
        const Box all{0, 0, static_cast<float>(w), static_cast<float>(h)};
        g.rrect(Box{0, 0, all.w, coverH()}, dp(theme::kKey), theme::kBar);
        if (f.first.empty()) g.icon(ui::path::kFolder, Box{0, 0, all.w, coverH() + dp(6)}, dp(46), theme::kOutline);
        const float gap = dp(6), cw = std::floor((all.w - 3 * gap) * 0.5f), ch = std::floor((coverH() - 2 * gap) * 0.5f);
        for (size_t k = 0; k < f.first.size(); ++k) {
            const Box b{gap + static_cast<float>(k % 2) * (cw + gap), gap + static_cast<float>(k / 2) * (ch + gap), cw, ch};
            g.rrect(b, dp(theme::kCel), theme::kPaper);
            g.clip(b);
            picture(g, f.first[k], false, b, dp(3));
            g.unclip();
        }
        g.icon(ui::path::kFolder, Box{dp(1), coverH() + dp(3), dp(20), dp(24)}, dp(17), theme::kBlue);
        label(g, all, f.is.name, note, dp(25));
        trim();
        return p;
    }
    /** O nome, a linha de baixo e os três pontos de um cartão. */
    void label(Painter& g, const Box& all, const std::string& name, const std::string& note, float x) const {
        g.text(font_, fitted(name, dp(13), all.w - x - dp(34)), x, coverH() + dp(20), dp(13), theme::kStrong);
        g.text(font_, fitted(note, dp(theme::kNote), all.w - dp(3 + 30)), dp(3), coverH() + dp(37), dp(theme::kNote), theme::kSoft);
        g.icon(ui::path::kMore, moreBox(all), dp(18), theme::kInk);
    }
    /** Não guarda cartões sem fim. */
    void trim() {
        while (cards_.size() > 48) {
            auto old = cards_.begin();
            for (auto it = cards_.begin(); it != cards_.end(); ++it) if (it->second.used < old->second.used) old = it;
            if (old->second.used == turn_) break;
            cards_.erase(old);
        }
    }
    /** A capa de um projeto dentro de [top], com as proporções da folha: um TikTok vê-se ao alto. */
    void picture(Painter& g, const shelf::Card& c, bool bin, const Box& top, float margin) const {
        const float k = std::min((top.w - 2 * margin) / static_cast<float>(c.w), (top.h - 2 * margin) / static_cast<float>(c.h));
        const float fw = std::max(dp(4), std::round(c.w * k)), fh = std::max(dp(4), std::round(c.h * k));
        const Box sheet{std::round(top.x + (top.w - fw) * 0.5f), std::round(top.y + (top.h - fh) * 0.5f), fw, fh};
        cover::Picture pic;
        if (cover::load(shelf_.cover(c.id, bin), &pic)) {
            const int sw = static_cast<int>(sheet.w), sh = static_cast<int>(sheet.h);
            std::vector<uint8_t> small(static_cast<size_t>(sw) * sh * 4);
            dthumb::downscale(pic.rgba.data(), pic.w, pic.h, small.data(), sw, sh);
            g.image(small, sw, sh, sheet, dp(theme::kCel));
        } else {
            g.rrect(sheet, dp(theme::kCel), c.solid || c.cut || c.photo ? theme::kCell : theme::kWhite);  // a capa ainda se está a fazer
        }
    }

    Box firstButton() const { return Box{rail() + (topBar().w - (sector_ != Sector::Motion ? dp(150) : dp(150 + 10 + 130))) * 0.5f, h_ * 0.5f + dp(48), dp(150), dp(42)}; }
    Box secondButton() const { const Box a = firstButton(); return Box{a.x + a.w + dp(10), a.y, dp(130), a.h}; }

    /** Um cartão pintado, no sítio dele; só da linha [from] para baixo. */
    void paste(const Painted& p, const Box& b, uint8_t* dst, int stride, int from) const {
        const int x0 = static_cast<int>(std::floor(b.x)), y0 = static_cast<int>(std::floor(b.y)), skip = std::max(0, -x0), n = std::min(p.w, w_ - x0) - skip;
        if (n <= 0) return;
        for (int y = std::max(0, from - y0); y < p.h && y0 + y < h_; ++y)
            std::memcpy(dst + static_cast<size_t>(y0 + y) * stride + static_cast<size_t>(x0 + skip) * 4, &p.rgba[(static_cast<size_t>(y) * p.w + skip) * 4], static_cast<size_t>(n) * 4);
    }
    void ring(Painter& g, const Box& b, int from, uint32_t color = theme::kAccent) const {
        g.clip(Box{0, static_cast<float>(from), static_cast<float>(w_), static_cast<float>(h_ - from)});
        g.border(Box{b.x, b.y, b.w, coverH()}, dp(theme::kKey), dp(2), color);  // só a capa
        g.unclip();
    }
    void shadeCard(Painter& g, const Box& b, int from) const {
        g.clip(Box{0, static_cast<float>(from), static_cast<float>(w_), static_cast<float>(h_ - from)});
        g.rrect(b, dp(theme::kKey), (theme::kBack & 0xFFFFFFu) | 0xB0000000u);
        g.unclip();
    }
    /** O projeto que vai na mão, e o que acontece se se largar aqui. */
    void carry(Painter& g, uint8_t* dst, int stride, const Hit& over) {
        const Box c = cardBox(chosen_);
        Box b{c.x, c.y - dp(5), c.w, c.h};
        if (carried_) { b.x = lx_ - c.w * 0.5f; b.y = ly_ - c.h * 0.6f; }
        if (!folder_.empty()) {
            const Box t = topBar();
            g.rrect(t, 0, over.b == Btn::Back ? theme::kBlue : theme::kBar);
            g.icon(kBackIcon, backButton(), dp(20), theme::kStrong);
            g.text(font_, tr("Larga aqui para tirar da pasta"), rail() + dp(56), t.h * 0.5f + dp(5), dp(14), theme::kStrong);
        }
        paste(card(chosen_), b, dst, stride, 0);
        g.border(b, dp(theme::kKey), dp(2), theme::kAccent);
        if (!folder_.empty()) return;
        const bool aimed = over.b == Btn::Card || over.b == Btn::Folder;
        const std::string say = !aimed ? folders_.empty() ? tr("Arrasta para cima de outro projeto e faz uma pasta") : tr("Arrasta para uma pasta") : over.b == Btn::Card ? tr("Juntar os dois numa pasta") : lang::with(tr("Pôr em “%”"), {folders_[static_cast<size_t>(over.i)].is.name});
        const float ts = dp(12), tw = font_.width(say, ts) + dp(28);
        const Box tag{(w_ - tw) * 0.5f, h_ - dp(46), tw, dp(32)};
        g.rrect(tag, dp(16), aimed ? theme::kBlue : theme::kBar);
        middle(g, say, tag, ts, aimed ? theme::kWhite : theme::kStrong);
    }

    void drawGrid(Painter& g, uint8_t* dst, int stride) {
        const int from = static_cast<int>(topBar().h);
        const bool about = sheet_ == Sheet::Menu || (sheet_ == Sheet::Write && !(writing_ == Btn::NewFolder && with_.empty())) || sheet_ == Sheet::Discard || sheet_ == Sheet::Destroy || sheet_ == Sheet::Move || sheet_ == Sheet::Break;
        const Hit over = lifting_ ? under() : Hit{};
        for (int i = 0; i < static_cast<int>(list_.size()); ++i) {
            const Box b = cardBox(i);
            if (b.y > h_ || b.y + b.h < from) continue;
            paste(card(i), b, dst, stride, from);
            if (lifting_ && i == chosen_) shadeCard(g, b, from);
            else if (pressed(Btn::Card, i) || (about && !onFolder_ && chosen_ == i) || over == Hit{Btn::Card, i}) ring(g, b, from);
        }
        for (int i = 0; i < static_cast<int>(folders_.size()); ++i) {
            const Box b = folderBox(i);
            if (b.y > h_ || b.y + b.h < from) continue;
            paste(group(i), b, dst, stride, from);
            if (pressed(Btn::Folder, i) || (about && onFolder_ && chosen_ == i) || over == Hit{Btn::Folder, i}) ring(g, b, from);
            else if (lifting_) ring(g, b, from, theme::kBlue);  // aqui pode largar-se
        }
        const Box t = topBar();
        g.rrect(t, 0, theme::kBack);
        const bool bin = page_ == Page::Bin;
        if (bin) {
            g.icon(kBackIcon, backButton(), dp(20), pressed(Btn::Back) ? theme::kAccent : theme::kInk);
            g.text(font_, tr("Apagados"), rail() + dp(54), dp(33), dp(18), theme::kStrong);
            if (!bare()) button(g, newButton(), tr("Esvaziar"), Btn::Empty, theme::kCell, kBinIcon);
            g.text(font_, tr("Toca num projeto para o recuperar"), rail() + dp(54) + font_.width(tr("Apagados"), dp(18)) + dp(14), dp(33), dp(11), theme::kSoft);
        } else {
            const std::string* open = nullptr;
            for (const shelf::Folder& f : all_) if (f.id == folder_) open = &f.name;
            const float x = rail() + dp(open ? 56 : 18), room = (binned_ ? binButton() : folderButton()).x - x - dp(12);
            if (open) g.icon(kBackIcon, backButton(), dp(20), pressed(Btn::Back) ? theme::kAccent : theme::kInk);
            const std::string name = fitted(open ? *open : std::string(sectorName(sector_)), dp(20), room);
            g.text(font_, name, x, dp(34), dp(20), theme::kStrong);
            if (const int n = static_cast<int>(list_.size()); n && !open) g.text(font_, std::to_string(n), x + font_.width(name, dp(20)) + dp(9), dp(34), dp(13), theme::kSoft);
            if (!bare()) { button(g, newButton(), newName(), Btn::New, theme::kBlue, ui::path::kAdd); if (paid(sector_)) mark(g, newButton()); }
            if (!bare() && sector_ == Sector::Motion) button(g, importButton(), tr("Importar"), Btn::Import, theme::kCell, ui::path::kImage);
            const auto corner = [&](const Box& b, const char* icon, Btn k) {  // só o desenho, sem caixa, como a seta de voltar
                if (pressed(k)) g.rrect(b, dp(theme::kKey), theme::kAccent);
                g.icon(icon, b, dp(21), pressed(k) ? theme::kDark : theme::kInk);
            };
            if (!open) corner(folderButton(), ui::path::kNewFolder, Btn::NewFolder);
            if (binned_) corner(binButton(), kBinIcon, Btn::Bin);
        }
        if (lifting_) carry(g, dst, stride, over);
        if (!bare()) return;
        const Box mid{rail(), h_ * 0.5f - dp(18), topBar().w, dp(30)};
        if (bin) { middle(g, tr("Não há nada apagado"), mid, dp(15), theme::kSoft); return; }
        const float cx = mid.x + mid.w * 0.5f, cy = h_ * 0.5f - dp(62);
        g.circle(cx, cy, dp(34), (theme::kBlue & 0xFFFFFFu) | 0x2E000000u);
        g.icon(folder_.empty() ? sectorIcon(sector_) : ui::path::kFolder, Box{cx - dp(20), cy - dp(20), dp(40), dp(40)}, dp(34), theme::kBlue);
        const bool in = !folder_.empty();
        middle(g, in ? tr("Esta pasta está vazia") : sector_ == Sector::Solid ? tr("Ainda não há cenas 3D") : sector_ == Sector::Cut ? tr("Ainda não há vídeos") : sector_ == Sector::Photo ? tr("Ainda não há fotos") : tr("Ainda não há projetos"), mid, dp(20), theme::kStrong);
        middle(g, sector_ == Sector::Solid ? tr("Modela aqui os teus cenários e usa-os nas animações") : sector_ == Sector::Cut ? tr("Junta vídeos, fotos, textos e música na mesma linha do tempo") : sector_ == Sector::Photo ? tr("Retoca, corta, dá cor e junta fotos em camadas") : in ? tr("Cria aqui um projeto, ou traz um que já tenhas") : tr("Cria o primeiro e começa a desenhar"),
               Box{mid.x, mid.y + dp(30), mid.w, dp(24)}, dp(12.5f), theme::kSoft);
        button(g, firstButton(), newName(), Btn::New, theme::kBlue, ui::path::kAdd);
        if (paid(sector_)) mark(g, firstButton());
        if (sector_ == Sector::Motion) button(g, secondButton(), tr("Importar"), Btn::Import, theme::kCell, ui::path::kImage);
    }

    // ---------- os setores ----------
    static const char* sectorName(Sector s) { return s == Sector::Solid ? tr("Modelagem 3D") : s == Sector::Cut ? tr("Edição") : s == Sector::Photo ? tr("Fotografia") : tr("Animação"); }
    static const char* sectorIcon(Sector s) { return s == Sector::Solid ? ui::path::kCube : s == Sector::Cut ? ui::path::kMovie : s == Sector::Photo ? ui::path::kImage : ui::path::kBrush; }
    const char* newName() const { return sector_ == Sector::Solid ? tr("Nova cena") : sector_ == Sector::Cut ? tr("Novo vídeo") : sector_ == Sector::Photo ? tr("Nova foto") : tr("Novo projeto"); }
    static uint32_t blend(uint32_t a, uint32_t b, float k) {
        uint32_t c = 0xFF000000u;
        for (int s = 0; s < 24; s += 8) c |= static_cast<uint32_t>(static_cast<float>(a >> s & 255) + (static_cast<float>(b >> s & 255) - static_cast<float>(a >> s & 255)) * k + 0.5f) << s;
        return c;
    }
    /** A coluna dos setores. [k]: quanto a marca já andou do setor de antes para o de agora. */
    void drawRail(Painter& g, float k) const {
        g.rrect(Box{0, 0, rail(), static_cast<float>(h_)}, 0, theme::kPaper);
        const Box a = sectorBox(static_cast<int>(slide_ ? from_ : sector_)), z = sectorBox(static_cast<int>(sector_));
        const Box mark{z.x, a.y + (z.y - a.y) * k, z.w, z.h};
        g.rrect(mark, dp(theme::kPanel), theme::kBlue);
        for (int i = 0; i < kSectors; ++i) {
            const Sector s = static_cast<Sector>(i);
            const Box b = sectorBox(i);
            if (pressed(Btn::Sector, i) && s != sector_) g.rrect(b, dp(theme::kPanel), theme::kPress);
            const float on = std::max(0.f, 1.f - std::fabs(mark.y - b.y) / b.h);  // fica branco à medida que a marca chega
            const uint32_t ink = blend(theme::kInk, theme::kWhite, on);
            const char* const name = i == 0 ? tr("Animação") : i == 1 ? tr("Modelar") : i == 2 ? tr("Editar") : tr("Fotos");
            g.icon(sectorIcon(s), Box{b.x, b.y + b.h * 0.5f - dp(23), b.w, dp(26)}, dp(24), ink);
            middle(g, name, Box{b.x, b.y + b.h * 0.5f + dp(5), b.w, dp(16)}, dp(11.5f), ink);
        }
        const auto low = [&](const Box& b, const char* icon, Btn h) {
            if (pressed(h)) g.rrect(b, dp(theme::kPanel), theme::kPress);
            g.icon(icon, b, dp(22), theme::kInk);
        };
        low(learnButton(), kLearnIcon, Btn::Learn);
        if (pro_.account) {
            const Box b = proButton(), z{b.x + dp(5), b.y + dp(10), b.w - dp(10), dp(24)};
            if (pressed(Btn::Pro)) g.rrect(b, dp(theme::kPanel), theme::kPress);
            if (pro::on()) g.rrect(z, dp(12), theme::kBlue); else g.border(z, dp(12), dp(1.5f), theme::kInk);
            middle(g, "Pro", z, dp(12), pro::on() ? theme::kWhite : theme::kInk);
        }
        low(settingsButton(), kGearIcon, Btn::Settings);
    }
    void settleSlide() { slide_ = 0; slideU_ = 0; was_ = {}; come_ = {}; }

    void title(Painter& g, const char* s, float x, float y) const { g.text(font_, s, x, y, dp(11), theme::kSoft); }
    void value(Painter& g, const Box& b, const std::string& s, Btn k) const {
        g.rrect(b, dp(theme::kKey), theme::kDark);
        if (pressed(k)) g.border(b, dp(9), dp(1), theme::kAccent);
        g.text(font_, fitted(s, dp(14), b.w - dp(24)), b.x + dp(12), b.y + b.h * 0.5f + dp(14) * 0.36f, dp(14), theme::kStrong);
    }
    /** As guias em ponto pequeno, na folha [s] desenhada a [k]. */
    void guides(Painter& g, const field::Field& f, const Box& s, float k) const {
        std::vector<field::Rule> lines;
        std::vector<field::Hole> holes;
        field::rules(f, &lines, &holes);
        for (const field::Rule& l : lines) g.line(s.x + l.x0 * k, s.y + l.y0 * k, s.x + l.x1 * k, s.y + l.y1 * k, l.kind == 0 ? dp(0.9f) : dp(0.5f), l.kind == 0 ? 0xFF4A6FA5u : 0xFF8FB0D9u);
        for (const field::Hole& o : holes) g.line(s.x + o.x0 * k - 0.1f, s.y + o.y * k, s.x + o.x1 * k + 0.1f, s.y + o.y * k, std::max(dp(1.6f), 2.f * o.r * k), 0xFF2A2F36u);
    }
    void drawLearn(Painter& g) const {
        const std::vector<int> these = lessons();
        for (int at = 0; at < static_cast<int>(these.size()); ++at) {
            const int i = these[static_cast<size_t>(at)];
            const Box b = lessonBox(at);
            if (b.y > h_ || b.y + b.h < topBar().h) continue;
            const learn::Lesson& l = learn::lessons()[static_cast<size_t>(i)];
            const bool on = pressed(Btn::Lesson, i);
            g.rrect(b, dp(theme::kKey), on ? theme::kActive : theme::kPaper);
            const Box pic{b.x + dp(10), b.y + dp(10), dp(40), dp(40)};
            g.rrect(pic, dp(theme::kKey), theme::kCell);
            if (l.icon == ui::Tool::Swatch && !l.signed_) g.circle(pic.x + pic.w * 0.5f, pic.y + pic.h * 0.5f, dp(11), theme::kBlue);
            else if (l.signed_) ui::sign(g, l.sign, pic, dp(20), theme::kInk);
            else ui::glyph(g, l.icon, pic, dp(20), density, theme::kInk);
            const float right = b.x + b.w - dp(knows(l.id) ? 40 : 10), tag = learn::toolOf(l) >= 0 ? ui::proMark(g, font_, right, b.y + b.h * 0.5f, density) : 0.f, room = right - tag - b.x - dp(tag > 0 ? 68 : 60);
            g.text(font_, fitted(tr(l.name), dp(13.5f), room), b.x + dp(60), b.y + dp(26), dp(13.5f), theme::kStrong);
            g.text(font_, fitted(tr(l.about), dp(11), room), b.x + dp(60), b.y + dp(44), dp(11), theme::kSoft);
            if (knows(l.id)) {
                const Box c{b.x + b.w - dp(32), b.y + dp(19), dp(22), dp(22)};
                g.circle(c.x + dp(11), c.y + dp(11), dp(11), theme::kBlue);
                ui::sign(g, ui::Sign::Check, c, dp(14), theme::kWhite);
            }
        }
        g.rrect(topBar(), 0, theme::kBack);
        g.icon(kBackIcon, backButton(), dp(20), pressed(Btn::Back) ? theme::kAccent : theme::kInk);
        g.text(font_, tr("Aprender"), dp(54), dp(33), dp(18), theme::kStrong);
        g.text(font_, tr("Aprende a fazer: cada lição demora menos de um minuto"), dp(54) + font_.width(tr("Aprender"), dp(18)) + dp(14), dp(33), dp(11), theme::kSoft);
    }
    void drawNew(Painter& g) const {
        g.icon(kBackIcon, backButton(), dp(20), pressed(Btn::Back) ? theme::kAccent : theme::kInk);
        g.text(font_, newName(), dp(54), dp(33), dp(18), theme::kStrong);
        button(g, createButton(), tr("Criar"), Btn::Create, theme::kBlue);
        const Format& f = kFormats[format_];
        const Box p = previewBox();
        g.rrect(p, dp(theme::kPanel), theme::kBar);
        const field::Field sheet = field::make(sheetW(), sheetH(), paper_);
        const float pw = static_cast<float>(sheet.w), ph = static_cast<float>(sheet.h), room = p.h - dp(16 + 66), k = std::min((p.w - dp(32)) / pw, room / ph);
        const Box s{p.x + (p.w - pw * k) * 0.5f, p.y + dp(16) + (room - ph * k) * 0.5f, std::max(dp(2), pw * k), std::max(dp(2), ph * k)};
        g.rrect(s, dp(2), theme::kWhite);
        g.border(s, dp(2), dp(1), theme::kOutline);
        if (sheet.shown) guides(g, sheet, s, k);
        if (format_ == kCustom) {
            value(g, widthBox(), std::to_string(customW_), Btn::Width);
            value(g, heightBox(), std::to_string(customH_), Btn::Height);
            middle(g, "×", Box{widthBox().x + widthBox().w, widthBox().y, dp(24), widthBox().h}, dp(14), theme::kSoft);
        } else {
            middle(g, tr(f.name), Box{p.x, p.y + p.h - dp(50), p.w, dp(18)}, dp(13), theme::kStrong);
            middle(g, std::string(f.ratio) + "   " + std::to_string(f.w) + " × " + std::to_string(f.h), Box{p.x, p.y + p.h - dp(31), p.w, dp(16)}, dp(11), theme::kSoft);
        }

        const char* names[5] = {tr("Nome"), tr("Modo"), tr("Formato"), tr("Folha"), tr("Velocidade")};
        for (int i = 0; i < 5; ++i) {
            const Box b = lineBox(i);
            const float x = b.x - dp(kLabel), y = b.y + b.h * 0.5f;
            g.text(font_, names[i], x, y + dp(i == 4 ? -2.f : 13 * 0.36f), dp(13), theme::kInk);
            if (i == 4) g.text(font_, fitted(tr("frames por segundo"), dp(9.5f), dp(kLabel - 6)), x, y + dp(11), dp(9.5f), theme::kSoft);
            if (i) g.rrect(b, dp(theme::kKey), theme::kBar);
        }
        value(g, nameBox(), name_, Btn::Name);
        for (int i = 0; i < 2; ++i) choice(g, modeBox(i), i ? tr("Boneco (rig)") : tr("Quadro a quadro"), puppet_ == (i == 1));
        mark(g, modeBox(1));
        for (int i = 0; i < kFormatCount; ++i) {  // cada formato com a forma dele
            const Box b = formatBox(i);
            const bool on = i == format_;
            if (on) g.rrect(b.inset(dp(3)), dp(theme::kKey), theme::kAccent);
            const uint32_t ink = on ? theme::kDark : theme::kInk;
            const float fw = i == kCustom ? 1.f : static_cast<float>(kFormats[i].w), fh = i == kCustom ? 1.f : static_cast<float>(kFormats[i].h), z = dp(26) / std::max(fw, fh);
            const Box shape{b.x + (b.w - fw * z) * 0.5f, b.y + dp(9) + (dp(26) - fh * z) * 0.5f, fw * z, fh * z};
            if (i == kCustom) g.icon(ui::path::kAdd, shape, dp(22), ink); else g.border(shape, dp(2), dp(1.75f), ink);
            middle(g, fitted(tr(kFormats[i].brief), dp(11), b.w - dp(8)), Box{b.x, b.y + b.h - dp(24), b.w, dp(14)}, dp(11), on ? theme::kDark : theme::kStrong);
        }
        for (int i = 0; i < field::kPapers; ++i) choice(g, paperBox(i), tr(field::kNames[i]), i == paper_);
        const bool own = std::find(std::begin(kRates), std::end(kRates), rate_) == std::end(kRates);
        for (int i = 0; i <= kRateCount; ++i) choice(g, rateBox(i), i < kRateCount ? std::to_string(kRates[i]) : own ? std::to_string(rate_) : tr("Outro"), i < kRateCount ? kRates[i] == rate_ : own);
    }
    /** Uma opção dentro da linha dela. */
    /** A marca do Pro no canto de [b]. */
    void mark(Painter& g, const Box& b) const { ui::proMark(g, font_, b.x + b.w + dp(3), b.y + dp(1), density); }
    void choice(Painter& g, const Box& b, const std::string& name, bool on) const {
        if (on) g.rrect(b.inset(dp(3)), dp(theme::kKey), theme::kAccent);
        middle(g, name, b, std::min(dp(13), dp(13) * (b.w - dp(10)) / std::max(1.f, font_.width(name, dp(13)))), on ? theme::kDark : theme::kStrong);
    }

    void drawSheet(Painter& g) const {
        if (sheet_ == Sheet::None) return;
        if (sheet_ == Sheet::Menu) {
            panel(g, menuBox());
            const std::vector<const char*> v = items();
            for (int i = 0; i < static_cast<int>(v.size()); ++i) {
                const Box b = itemBox(i);
                if (pressed(Btn::Item, i)) g.rrect(b, dp(theme::kKey), theme::kCell);
                const bool danger = i + 1 == static_cast<int>(v.size());
                if (danger) g.rrect(Box{b.x + dp(8), std::round(b.y - dp(5)), b.w - dp(16), dp(1)}, 0.f, theme::kTintOn);
                g.text(font_, v[static_cast<size_t>(i)], b.x + dp(12), b.y + b.h * 0.5f + dp(13) * 0.36f, dp(13), danger ? theme::kDanger : theme::kStrong);
            }
            return;
        }
        shade(g);
        if (sheet_ == Sheet::Move) {
            const Box m = moveBox();
            panel(g, m);
            g.clip(Box{m.x, m.y + dp(2), m.w, m.h - dp(4)});
            const std::vector<Place> v = places();
            for (int i = 0; i < static_cast<int>(v.size()); ++i) {
                const Box b = placeBox(i);
                if (pressed(Btn::Place, i)) g.rrect(b, dp(theme::kKey), theme::kCell);
                g.icon(v[static_cast<size_t>(i)].icon, Box{b.x + dp(8), b.y, dp(22), b.h}, dp(18), v[static_cast<size_t>(i)].icon == ui::path::kFolder ? theme::kBlue : theme::kInk);
                g.text(font_, fitted(v[static_cast<size_t>(i)].name, dp(13), b.w - dp(50)), b.x + dp(38), b.y + b.h * 0.5f + dp(13) * 0.36f, dp(13), theme::kStrong);
            }
            g.unclip();
            return;
        }
        if (sheet_ == Sheet::From) {
            panel(g, fromBox());
            for (int i = 0; i < 2; ++i) {
                const Box b = fromItem(i);
                if (pressed(Btn::From, i)) g.rrect(b, dp(theme::kKey), theme::kCell);
                g.text(font_, i ? tr("Sequência de imagens (ZIP)") : tr("Imagens ou vídeo"), b.x + dp(12), b.y + b.h * 0.5f + dp(13) * 0.36f, dp(13), theme::kStrong);
            }
            return;
        }
        if (sheet_ == Sheet::Album || sheet_ == Sheet::Zip) {
            panel(g, albumBox());
            if (sheet_ == Sheet::Zip) album_.drawHelp(g, albumBox()); else album_.draw(photos, g, albumBox());
            return;
        }
        if (sheet_ == Sheet::Write) {
            const Box m = writeBox();
            panel(g, m);
            const char* what = writing_ == Btn::Settings ? tr("O teu nome") : writing_ == Btn::Width ? tr("Largura (64 a 4096)") : writing_ == Btn::OwnRate ? tr("Frames por segundo (1 a 60)") : writing_ == Btn::Height ? tr("Altura (64 a 4096)") : writing_ == Btn::NewFolder || writing_ == Btn::Folder ? tr("Nome da pasta") : tr("Nome do projeto");
            title(g, what, m.x + dp(12), m.y + dp(19));
            field_.draw(g, font_, fieldBox(), density, writing_ == Btn::OwnRate ? "18" : digits() ? "1080" : what);
            button(g, dropBox(), tr("Cancelar"), Btn::No, theme::kCell);
            button(g, keepBox(), tr("OK"), Btn::Yes, theme::kBlue);
            return;
        }
        const Box a = askBox();
        panel(g, a);
        const bool empty = sheet_ == Sheet::Empty, forever = empty || sheet_ == Sheet::Destroy, folder = sheet_ == Sheet::Break;
        g.text(font_, fitted(folder ? lang::with(tr("Apagar a pasta “%”?"), {group().name}) : empty ? lang::with(tr("Apagar tudo e libertar %?"), {shelf::weight(heap())}) : forever ? tr("Apagar para sempre?") : lang::with(tr("Apagar “%”?"), {chosen().name}), dp(15), a.w - dp(28)), a.x + dp(14), a.y + dp(32), dp(15), theme::kStrong);
        g.text(font_, folder ? tr("Os projetos não se apagam: ficam fora da pasta.") : forever ? tr("Depois disto já não há maneira de o recuperar.") : tr("Fica 30 dias nos apagados, se mudares de ideias."), a.x + dp(14), a.y + dp(56), dp(theme::kNote), theme::kSoft);
        button(g, noBox(), tr("Cancelar"), Btn::No, theme::kCell);
        button(g, yesBox(), tr("Apagar"), Btn::Yes, kRed);
    }

    shelf::Shelf& shelf_;
    const font::Font& font_;
    int w_ = 0, h_ = 0;
    std::set<std::string> known_;  // as lições já feitas
    Sector sector_ = Sector::Motion, from_ = Sector::Motion;
    Box touched_;
    bool onCard_ = false;
    int slide_ = 0;        // a mudar de setor: 1 para baixo na coluna, -1 para cima
    float slideU_ = 0;
    int64_t slideAt_ = 0;
    std::vector<uint8_t> was_, come_;  // a página de antes e a de agora, enquanto uma desliza
    Page page_ = Page::Projects;
    Sheet sheet_ = Sheet::None;
    std::vector<shelf::Card> list_;
    std::vector<shelf::Folder> all_;     // todas as pastas
    std::vector<Group> folders_;         // as que se veem: só fora delas
    std::string folder_;                 // a que está aberta
    std::vector<std::string> with_;      // os projetos que vão para a pasta que se está a criar
    float outside_ = 0, placeAt_ = 0;    // onde ia a lista fora da pasta; a lista de Mudar de pasta
    bool onFolder_ = false, lifting_ = false, carried_ = false;  // o menu é o de uma pasta; tem-se um projeto na mão, e já saiu do lugar
    size_t binned_ = 0;
    int chosen_ = 0;
    Want want_;
    // projeto novo
    std::string name_;
    bool puppet_ = false;
    int format_ = 0, customW_ = 1280, customH_ = 720, rate_ = 12, paper_ = field::Plain;
    album::Album album_{density, font_};  // a galeria, para importar
    settings::Settings settings_{density, font_};
    bool stirred_ = false;
    counter::Counter pro_{density, font_};
    media::Finder::Open seek_;
    Page behind_ = Page::Projects;  // de onde se foi ver o Pro, e o que se faz ao voltar
    Want then_;
    bool filming_ = false;  // o que se está a escolher é para um vídeo novo
    Haul haul_;
    typing::Field field_;
    Btn writing_ = Btn::None;
    bool facing_ = false;  // a galeria abriu-se para a foto do perfil
    // dedo
    int ptr_ = -1;
    Hit down_;
    float dx_ = 0, dy_ = 0, lx_ = 0, ly_ = 0, scroll_ = 0, speed_ = 0;  // speed_ em píxeis por ms
    int64_t downT_ = 0, lastT_ = 0, last_ = 0, now_ = static_cast<int64_t>(std::time(nullptr));
    bool dragging_ = false, held_ = false, stopped_ = false;
    std::string toast_, busy_;
    int64_t toastUntil_ = 0;
    std::future<std::string> copying_;
    ui::MaskCache masks_, cardMasks_;
    std::map<std::string, Painted> cards_;
    uint64_t turn_ = 0;
};

}  // namespace studio::home
