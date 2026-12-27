// A secretária: junta a estante dos projetos, o ecrã deles e a sessão de desenho, e trata do que acontece entre uns e outros: criar,
// abrir (com recuperação, se for preciso), gravar, voltar à lista. Sem Android: os testes percorrem-na como quem usa a app.
#pragma once
#include <memory>
#include <string>

#include "studio_app.hpp"
#include "studio_cover.hpp"
#include "studio_home.hpp"
#include "studio_shelf.hpp"
#include "studio_ui.hpp"

namespace studio::desk {

class Desk {
public:
    /** [root]: a pasta da aplicação. A [ui] já tem as letras e a densidade. */
    Desk(const std::string& root, app::Session& s, ui::Ui& u) : session_(s), ui_(u), shelf_(root), home_(shelf_, u.letters()) { home_.density = u.density; }

    bool atHome() const { return !session_.isOpen(); }
    home::Home& home() { return home_; }
    shelf::Shelf& shelf() { return shelf_; }
    const std::string& current() const { return id_; }

    /** Uma vez por volta. true = é preciso voltar a desenhar. */
    bool tick(int64_t t) {
        bool redraw = false;
        if (atHome()) {
            if (covers_.finished()) { home_.recover(); redraw = true; }
            redraw = home_.tick(t) || redraw;
            redraw = serve(t) || redraw;
            return redraw;
        }
        if (session_.unsaved() && t >= warnAt_) {
            ui_.announce("Não foi possível guardar: liberta espaço no telemóvel", t, 6000);
            warnAt_ = t + 20000;
            redraw = true;
        }
        if (ui_.takeLeaving()) { leave(t); redraw = true; }
        return redraw;
    }
    /** Falta fazer algo já na próxima volta? */
    bool pressing() const { return atHome() && (job_.kind != home::Want::None || home_.moving()); }
    bool waiting() const { return covers_.working() || (atHome() && home_.waiting()); }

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
        if (session_.playing()) session_.play(false, t);
        session_.pointer(app::Cancel, 0, 0, 0, 0, t);
        if (!session_.save(false)) {
            ui_.announce("Não foi possível guardar: liberta espaço no telemóvel", t, 6000);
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
        session_.pointer(app::Cancel, 0, 0, 0, 0, t);
        if (session_.playing()) session_.play(false, t);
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
    /** O que o ecrã dos projetos pediu. Primeiro mostra-se o aviso; o trabalho faz-se na volta seguinte. */
    bool serve(int64_t t) {
        if (job_.kind == home::Want::None) {
            job_ = home_.take();
            if (job_.kind == home::Want::None) return false;
            home_.busy(job_.kind == home::Want::Open ? "A abrir “" + job_.name + "”…" : "A criar…");
            shown_ = false;
            return true;
        }
        if (!shown_) { shown_ = true; return true; }
        const home::Want w = job_;
        job_ = home::Want{};
        home_.busy("");
        if (w.kind == home::Want::Open) open(w, t); else create(w, t);
        return true;
    }
    void open(const home::Want& w, int64_t t) {
        if (!session_.open(shelf_.file(w.id), shelf_.known(w.id))) {
            home_.say("Não foi possível abrir: " + (session_.rescued().err.empty() ? session_.error() : session_.rescued().err), t, 6000);
            return;
        }
        enter(w.id);
        if (session_.rescued().ok) ui_.announce(session_.rescued().text(), t, 9000);
    }
    void create(const home::Want& w, int64_t t) {
        const std::string id = shelf_.reserve();
        if (id.empty() || !session_.create(shelf_.file(id), w.w, w.h, w.fps, shelf::Shelf::birth(id, w.name))) {
            home_.say("Não foi possível criar o projeto: liberta espaço no telemóvel", t, 6000);
            return;
        }
        enter(id);
    }
    void enter(const std::string& id) {
        id_ = id;
        shot_ = session_.revision();
        warnAt_ = 0;
        ui_.enter(session_);
    }

    app::Session& session_;
    ui::Ui& ui_;
    shelf::Shelf shelf_;
    home::Home home_;
    cover::Studio covers_;
    home::Want job_;
    bool shown_ = false;
    std::string id_;
    uint64_t shot_ = 0;
    int64_t warnAt_ = 0;
};

}  // namespace studio::desk
