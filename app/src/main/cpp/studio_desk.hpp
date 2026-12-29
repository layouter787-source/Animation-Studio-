// A secretária: junta a estante dos projetos, o ecrã deles e a sessão de desenho, e trata do que acontece entre uns e outros: criar,
// abrir (com recuperação, se for preciso), gravar, voltar à lista. Sem Android: os testes percorrem-na como quem usa a app.
#pragma once
#include <dirent.h>
#include <memory>
#include <string>

#include "studio_lang.hpp"
#include "studio_app.hpp"
#include "studio_cover.hpp"
#include "studio_export.hpp"
#include "studio_home.hpp"
#include "studio_safety.hpp"
#include "studio_shelf.hpp"
#include "studio_stills.hpp"
#include "studio_ui.hpp"

namespace studio::desk {

class Desk {
public:
    /** [root]: a pasta da aplicação. A [ui] já tem as letras e a densidade. */
    Desk(const std::string& root, app::Session& s, ui::Ui& u) : session_(s), ui_(u), shelf_(root), home_(shelf_, u.letters()) { 
        home_.density = u.density;
        u.room = [this] { return shelf_.room(); };
        home_.readLearned(root + "/licoes.txt");
        welcomed_ = root + "/bemvindo.txt";
        practices_ = root + "/treinos";
        ::mkdir(practices_.c_str(), 0700);
        if (DIR* d = ::opendir(practices_.c_str())) {  // folhas de treino que ficaram, se a app se fechou a meio de uma lição
            while (const dirent* e = ::readdir(d)) if (e->d_name[0] != '.') safety::keeper().discard(practices_ + "/" + e->d_name);
            ::closedir(d);
        }
        home_.chosenLook = [this] { return settings::Choice{ui_.look(), ui_.tone, lang::state().chosen}; };
        home_.chooseLook = [this](const settings::Choice& c) { ui_.setLook(c.look); ui_.setTone(c.tone); lang::state().chosen = c.tongue; };
    }

    /** Quem guarda o que se exporta, e quem pinta (a GPU; sem ela pinta-se na CPU). [painted]: acabou, pode largar o que tinha. */
    out::Device* device = nullptr;
    out::Paint paint;
    out::PaintFilm paintFilm;
    std::function<void()> painted;
    bool exporting() const { return exporter_.active(); }
    /** Deixa de exportar (a app vai fechar). */
    void stopExport() { if (exporter_.active()) { exporter_.stop(); if (painted) painted(); } }

    bool atHome() const { return !session_.isOpen(); }
    home::Home& home() { return home_; }
    shelf::Shelf& shelf() { return shelf_; }
    const std::string& current() const { return id_; }

    /** A primeira vez que a app se abre começa logo na primeira lição, e uma só vez: quem sair dela vai para os projetos. true = começou. */
    bool welcome(int64_t t) {
        if (welcomed_.empty()) return false;
        const std::string mark = std::exchange(welcomed_, std::string());
        if (::access(mark.c_str(), F_OK) == 0 || !atHome() || job_.kind != home::Want::None || finder_.busy()) return false;  // abriu-se com um ficheiro na mão: fica para a próxima
        if (std::FILE* f = std::fopen(mark.c_str(), "wb")) std::fclose(f); else return false;
        greeting_ = true;
        teach(0, t);
        return !atHome();
    }

    /** Uma vez por volta. true = é preciso voltar a desenhar. */
    bool tick(int64_t t) {
        bool redraw = false;
        if (std::shared_ptr<media::Reel> reel; (!atHome() || job_.kind == home::Want::None) && finder_.take(&reel)) {
            redraw = true;
            if (reel && reel->tune() && atHome()) { toHome_ = false; home_.busy(""); home_.say(tr("Abre primeiro o projeto e volta a mandar o som"), t, 5000); return true; }
            if (reel && reel->space() && atHome()) { toHome_ = false; home_.busy(""); home_.say(tr("Abre primeiro o projeto e volta a mandar o cenário"), t, 5000); return true; }
            if (!atHome() && toHome_) { toHome_ = false; ui_.reading(session_); }  // entretanto abriu-se um projeto: pergunta-se
            if (!atHome()) { if (!ui_.seeking()) ui_.offer(session_, std::move(reel), t); }  // já se quer outro: este não conta
            else if (toHome_) { home_.busy(""); if (reel) make(std::move(reel), t); else home_.say(tr("Não se conseguiu ler este ficheiro"), t, 5000); }
        }
        if (atHome()) {
            if (covers_.finished()) { home_.recover(); redraw = true; }
            redraw = home_.tick(t) || redraw;
            if (media::Finder::Open open = home_.takeSeek()) { receive(std::move(open), t); redraw = true; }
            redraw = serve(t) || redraw;
            return redraw;
        }
        if (session_.unsaved() && t >= warnAt_) {
            ui_.announce(tr("Não foi possível guardar: liberta espaço no telemóvel"), t, 6000);
            warnAt_ = t + 20000;
            redraw = true;
        }
        redraw = deliver(t) || redraw;
        if (lesson_ >= 0) if (const learn::Ask a = ui_.takeLesson(); a != learn::Ask::None) {
            const int next = lesson_ + 1;
            const bool greeting = greeting_;
            leave(t);
            if (a == learn::Ask::Next) { greeting_ = greeting; teach(next, t); }
            return true;
        }
        if (ui_.takeLeaving()) { leave(t); redraw = true; }
        if (ui_.seeking() && !finder_.busy()) { toHome_ = false; finder_.start(ui_.takeSeek()); }
        if (std::shared_ptr<media::Reel> reel = ui_.takeProject()) { if (leave(t)) make(std::move(reel), t); redraw = true; }
        return redraw;
    }
    /** Chegou um vídeo ou um ZIP de fora da app: abre-se noutro fio, e depois ou se pergunta para onde vai ou, na lista, faz-se um projeto. */
    void receive(media::Finder::Open how, int64_t t) {
        if (finder_.busy() || ui_.waitingImport() || exporting()) { say(exporting() ? tr("Espera que acabe de exportar") : tr("Espera que acabe esta importação"), t); return; }
        finder_.start(std::move(how));
        toHome_ = atHome();
        if (atHome()) home_.busy(tr("A ler o ficheiro…")); else ui_.reading(session_);
    }
    /** Falta fazer algo já na próxima volta? */
    bool pressing() const { return exporting() || (atHome() && (job_.kind != home::Want::None || home_.moving())); }
    bool waiting() const { return finder_.busy() || covers_.working() || (atHome() && home_.waiting()); }

    // ---------- escrever ----------
    /** O campo onde se está a escrever, ou nulo. */
    typing::Field* typing() { return atHome() ? home_.typing() : ui_.typing(); }
    void typed(const std::string& text, size_t caret, bool all) {
        if (!atHome()) ui_.typed(session_, text, caret, all);
        else if (typing::Field* f = home_.typing()) f->receive(text, caret, all);
    }
    void endTyping() { if (atHome()) home_.endTyping(); else ui_.endTyping(session_); }

    /** Guarda e volta à lista. Se não houver espaço para guardar, fica-se onde se está: nada se perde. */
    bool leave(int64_t t) {
        if (atHome()) return true;
        ui_.rest(session_, t);
        if (session_.playing()) session_.play(false, t);
        session_.pointer(app::Cancel, 0, 0, 0, 0, t);
        if (lesson_ >= 0) { endLesson(); return true; }
        if (!session_.save(false)) {
            ui_.announce(tr("Não foi possível guardar: liberta espaço no telemóvel"), t, 6000);
            return false;
        }
        covers_.shoot(session_, shelf_.cover(id_));
        session_.close();
        id_.clear();
        home_.show();
        return true;
    }
    /** A app vai para trás: fica tudo no disco. */
    void pause(int64_t t) {
        if (atHome()) return;
        ui_.rest(session_, t);
        session_.pointer(app::Cancel, 0, 0, 0, 0, t);
        if (session_.playing()) session_.play(false, t);
        if (lesson_ >= 0) return;  // a folha de treino não se guarda
        const bool changed = session_.revision() != shot_;
        session_.save();
        if (changed) covers_.shoot(session_, shelf_.cover(id_));
        shot_ = session_.revision();
    }
    /** O botão de voltar. false = sai-se da app. */
    bool back(int64_t t) {
        if (atHome()) return home_.back();
        if (!ui_.back(session_)) leave(t);
        return true;
    }
    /** Espera pelas capas (para os testes). */
    void finish() { covers_.wait(); }

private:
    /** Exportar: o que se pediu na interface, uma imagem por volta, e o fim. */
    bool deliver(int64_t t) {
        if (const ui::Ui::Out o = ui_.takeExport(); o != ui::Ui::Out::None && device && !exporting()) {
            if (!device->ready()) { ui_.exported(tr("Autoriza e volta a exportar"), t); return true; }
            session_.play(false, t);
            ui_.rest(session_, t);
            const auto name = session_.project()->doc.meta.find("name");
            const std::string called = out::fileName(name == session_.project()->doc.meta.end() ? "" : name->second);
            if (o != ui::Ui::Out::Project) {
                std::unique_ptr<out::Sink> to;
                const auto still = [&](const char* leaf, const char* end) { return std::make_pair(device->room() + leaf, [d = device, path = device->room() + leaf, whole = called + end] { return d->keep(path, whole); }); };
                if (o == ui::Ui::Out::Film) to = device->film(called);
                else if (o == ui::Ui::Out::Gif) { const auto at = still("/imagem.gif", ".gif"); to = std::make_unique<stills::Gif>(at.first, ui_.exportClear, at.second); }
                else { const auto at = still("/frames.zip", ".zip"); to = std::make_unique<stills::Sequence>(at.first, ui_.exportClear, at.second); }
                const int side = ui_.exportHeight();
                if (ui_.studio().on()) exporter_.film(session_, ui_.studio().reel().film(), side, std::move(to), ui_.exportGuides);
                else exporter_.film(session_, side, std::move(to), ui_.exportGuides);
            } else if (!session_.save()) { ui_.exported(tr("Não foi possível guardar: liberta espaço no telemóvel"), t); return true; }
            else exporter_.task([d = device, file = shelf_.file(id_), called] { return d->project(file, called); });
            sent_ = o;
            ui_.exporting(0, exporter_.total());
            return true;
        }
        if (ui_.takeStop()) { stopExport(); return true; }
        if (!exporting()) return false;
        exporter_.step(session_, paint, paintFilm);
        const out::Exporter::End end = exporter_.poll();
        if (end != out::Exporter::End::None) {
            if (painted) painted();
            ui_.exported(end != out::Exporter::End::Done ? tr("Não se conseguiu exportar") : sent_ == ui::Ui::Out::Film ? tr("Vídeo guardado na galeria") : sent_ == ui::Ui::Out::Gif ? tr("GIF guardado na galeria") : sent_ == ui::Ui::Out::Images ? tr("Imagens guardadas em Transferências") : tr("Projeto guardado em Transferências"), t);
            return true;
        }
        if (t - told_ < 200 && t >= told_) return false;  // o cartão só se pinta de vez em quando: o tempo é para o vídeo
        told_ = t;
        ui_.exporting(exporter_.written(), exporter_.total());
        return true;
    }
    /** O que o ecrã dos projetos pediu. Primeiro mostra-se o aviso; o trabalho faz-se na volta seguinte. */
    bool serve(int64_t t) {
        if (job_.kind == home::Want::None) {
            job_ = home_.take();
            if (job_.kind == home::Want::None) return false;
            home_.busy(job_.kind == home::Want::Open ? lang::with(tr("A abrir “%”…"), {job_.name}) : job_.kind == home::Want::Learn ? tr("A preparar a folha…") : tr("A criar…"));
            shown_ = false;
            return true;
        }
        if (!shown_) { shown_ = true; return true; }
        const home::Want w = job_;
        job_ = home::Want{};
        home_.busy("");
        if (w.kind == home::Want::Learn) teach(w.lesson, t); else if (w.kind == home::Want::Open) open(w, t); else create(w, t);
        return true;
    }
    void open(const home::Want& w, int64_t t) {
        if (!session_.open(shelf_.file(w.id), shelf_.known(w.id))) {
            home_.say(lang::with(tr("Não foi possível abrir: %"), {lang::reason(session_.rescued().err.empty() ? session_.error() : session_.rescued().err)}), t, 6000);
            return;
        }
        enter(w.id);
        if (w.sharing) ui_.askExport(session_);
        if (session_.rescued().ok) ui_.announce(session_.rescued().text(), t, 9000);
    }
    /** Uma folha de treino, à parte dos projetos: deita-se fora no fim. */
    void teach(int lesson, int64_t t) {
        const learn::Lesson* l = learn::find(lesson);
        if (!l) return;
        practice_ = practices_ + "/" + std::to_string(pfile::freshLineage());  // cada uma na sua pasta: a anterior apaga-se quando puder ser
        ::mkdir(practice_.c_str(), 0700);
        if (!session_.create(practice_ + "/projeto.studio", 1280, 720, 12, shelf::Shelf::birth("", tr("Treino")), l->paper == learn::Paper::Parts)) { home_.say(tr("Não foi possível abrir a folha de treino: liberta espaço no telemóvel"), t, 6000); forget(); return; }
        enter("");
        lesson_ = lesson;
        ui_.teach(session_, lesson);
    }
    void endLesson() {
        const learn::Lesson* l = learn::find(lesson_);
        if (l && ui_.coach().learned()) home_.learned(l->id);
        ui_.unteach(session_);
        ui_.enter(session_);
        session_.close();
        forget();
        lesson_ = -1;
        id_.clear();
        if (std::exchange(greeting_, false)) home_.show(); else home_.teach();
    }
    void forget() const { safety::keeper().discard(practice_); }
    void create(const home::Want& w, int64_t t) {
        const std::string id = shelf_.reserve();
        const field::Field f = field::make(w.w, w.h, w.paper);
        std::map<std::string, std::string> about = shelf::Shelf::birth(id, w.name);
        about.merge(field::toMeta(f));
        if (id.empty() || !session_.create(shelf_.file(id), f.w, f.h, w.fps, about, w.puppet)) {
            home_.say(tr("Não foi possível criar o projeto: liberta espaço no telemóvel"), t, 6000);
            return;
        }
        shelf_.put(id, home_.folder());
        enter(id);
    }
    /** Um projeto feito para isto: a folha, a velocidade e o nome são os dele. */
    void make(std::shared_ptr<media::Reel> reel, int64_t t) {
        if (!reel->project.empty()) { adopt(*reel, t); return; }
        const auto sheet = intake::sheetFor(reel->w, reel->h, 2560);
        const std::string id = shelf_.reserve();
        if (id.empty() || !session_.create(shelf_.file(id), sheet.first, sheet.second, reel->fps(), shelf::Shelf::birth(id, reel->name))) {
            home_.say(tr("Não foi possível criar o projeto: liberta espaço no telemóvel"), t, 6000);
            return;
        }
        shelf_.put(id, home_.folder());
        enter(id);
        ui_.bring(session_, std::move(reel), t, shelf_.room());
    }
    /** Um projeto exportado que volta: fica com um lugar novo na estante, e abre-se. */
    void adopt(const media::Reel& reel, int64_t t) {
        const std::string id = shelf_.reserve();
        if (id.empty() || std::rename(reel.project.c_str(), shelf_.file(id).c_str()) != 0) {
            home_.say(tr("Não foi possível criar o projeto: liberta espaço no telemóvel"), t, 6000);
            return;
        }
        for (const std::string& v : reel.videos) std::rename((reel.project + "." + v).c_str(), (shelf_.folder(id) + "/" + v).c_str());
        if (!shelf_.rename(id, reel.name) || !session_.open(shelf_.file(id), shelf_.known(id))) {
            shelf_.discard(id);
            shelf_.destroy(id);
            home_.refresh();
            home_.say(tr("Este ficheiro não é um projeto que se consiga abrir"), t, 6000);
            return;
        }
        shelf_.put(id, home_.folder());
        enter(id);
        if (session_.rescued().ok) ui_.announce(session_.rescued().text(), t, 9000);
    }
    void say(const std::string& text, int64_t t) { if (atHome()) home_.say(text, t, 4000); else ui_.announce(text, t, 4000); }
    void enter(const std::string& id) {
        home_.settle();
        id_ = id;
        shot_ = session_.revision();
        warnAt_ = 0;
        session_.setOutside(tones::colors(ui_.tone).around);
        ui_.enter(session_);
        if (lesson_ < 0 && !id.empty() && session_.puppet()) ui_.wake();
    }

    app::Session& session_;
    ui::Ui& ui_;
    media::Finder finder_;
    out::Exporter exporter_;
    ui::Ui::Out sent_ = ui::Ui::Out::None;  // o que se está a exportar
    int64_t told_ = 0;    // quando se disse à interface quanto falta
    bool toHome_ = false;  // o que se está a ler é para um projeto novo, pedido na lista
    shelf::Shelf shelf_;
    home::Home home_;
    cover::Studio covers_;
    home::Want job_;
    bool shown_ = false;
    std::string id_;
    uint64_t shot_ = 0;
    int64_t warnAt_ = 0;
    std::string practices_, practice_;  // a pasta das folhas de treino e a que está aberta
    std::string welcomed_;  // a marca de que já se deram as boas-vindas; vazio = já não há nada a ver
    bool greeting_ = false; // está-se nelas
    int lesson_ = -1;       // a lição aberta; -1 = é um projeto a sério
};

}  // namespace studio::desk
