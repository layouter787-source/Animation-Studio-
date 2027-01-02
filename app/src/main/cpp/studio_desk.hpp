// A secretária: junta a estante dos projetos, o ecrã deles e a sessão de desenho, e trata do que acontece entre uns e outros: criar,
// abrir (com recuperação, se for preciso), gravar, voltar à lista. Sem Android: os testes percorrem-na como quem usa a app.
#pragma once
#include <dirent.h>
#include <chrono>
#include <future>
#include <memory>
#include <string>

#include "studio_lang.hpp"
#include "studio_app.hpp"
#include "studio_cover.hpp"
#include "studio_export.hpp"
#include "studio_account.hpp"
#include "studio_cloud.hpp"
#include "studio_home.hpp"
#include "studio_safety.hpp"
#include "studio_shelf.hpp"
#include "studio_stills.hpp"
#include "studio_glbout.hpp"
#include "studio_space.hpp"
#include "studio_ui.hpp"
#include "studio_workshop.hpp"

namespace studio::desk {

class Desk {
public:
    /** [root]: a pasta da aplicação. A [ui] já tem as letras e a densidade. */
    Desk(const std::string& root, app::Session& s, ui::Ui& u) : session_(s), ui_(u), shelf_(root), home_(shelf_, u.letters()), workshop_(u.density, u.letters()), ferry_(root) {
        home_.density = u.density;
        u.room = [this] { return shelf_.room(); };
        u.scenes = [this] {
            std::vector<std::pair<std::string, std::string>> all;
            for (const shelf::Card& c : shelf_.list()) if (c.solid && c.frames > 0) all.push_back({c.id, c.name});
            return all;
        };
        u.scene = [this](const std::string& id, const std::string& name) -> media::Finder::Open { return [path = shelf_.scene(id), name] { return bringScene(path, name); }; };
        home_.readLearned(root + "/licoes.txt");
        home_.readSector(root + "/setor.txt");
        account_.open(root + "/conta.txt");
        home_.pro().account = &account_;
        home_.options().cloud.ferry = &ferry_;
        home_.options().cloud.shelf = &shelf_;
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
    /** Vai-se abrir ou fechar alguma coisa: é a altura de fotografar o ecrã como está, para a passagem. */
    std::function<void()> parting;
    bool exporting() const { return exporter_.active(); }
    /** Deixa de exportar (a app vai fechar). */
    void stopExport() { if (exporter_.active()) { exporter_.stop(); if (painted) painted(); } }

    bool atHome() const { return !session_.isOpen() && !making(); }
    /** Está aberta uma cena 3D? */
    bool making() const { return workshop_.on(); }
    ui::workshop::Workshop& workshop() { return workshop_; }
    /** Uma cena 3D da estante, pronta a entrar num filme. */
    static std::shared_ptr<media::Reel> bringScene(const std::string& path, const std::string& name) {
        auto s = std::make_shared<media::Space>();
        s->name = name;
        s->file = glbOf(path);
        if (s->file.empty()) return nullptr;
        s->opened = scenery::open(s->file);
        return s;
    }
    home::Home& home() { return home_; }
    pro::Account& account() { return account_; }
    cloud::Ferry& ferry() { return ferry_; }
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
        bool redraw = account_.tick() && atHome();
        redraw = sync(t) || redraw;
        if (atHome()) if (const pro::News n = account_.take(); n != pro::News::None) { home_.told(n, t); redraw = true; }
        if (covering_.valid() && covering_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { covering_.get(); home_.recover(); redraw = true; }
        if (sending_.valid() && sending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            home_.busy("");
            say(sending_.get() ? tr("Cena 3D guardada nas Transferências") : tr("Não se conseguiu exportar"), t);
            redraw = true;
        }
        if (making()) return tend(t) || redraw;
        if (!atHome() && ui_.takeQuit()) { leave(t); return true; }
        if (std::shared_ptr<media::Reel> reel; (!atHome() || job_.kind == home::Want::None) && finder_.take(&reel)) {
            redraw = true;
            if (reel && reel->tune() && atHome()) { toHome_ = false; home_.busy(""); home_.say(tr("Abre primeiro o projeto e volta a mandar o som"), t, 5000); return true; }
            if (reel && reel->space() && atHome()) { toHome_ = false; home_.busy(""); home_.say(tr("Abre primeiro o projeto e volta a mandar o cenário"), t, 5000); return true; }
            if (!atHome() && toHome_) { toHome_ = false; ui_.reading(session_); }  // entretanto abriu-se um projeto: pergunta-se
            if (!atHome()) { if (!ui_.seeking()) ui_.offer(session_, std::move(reel), t); }  // já se quer outro: este não conta
            else if (toHome_) { home_.busy(""); if (parting) parting(); const home::Haul haul = std::exchange(haul_, {}); if (reel && !haul.empty()) film(*reel, haul, t); else if (reel) make(std::move(reel), t); else home_.say(tr("Não se conseguiu ler este ficheiro"), t, 5000); }
        }
        if (atHome()) {
            if (covers_.finished()) { home_.recover(); redraw = true; }
            redraw = home_.tick(t) || redraw;
            if (media::Finder::Open open = home_.takeSeek()) { if (!finder_.busy()) haul_ = home_.takeHaul(); receive(std::move(open), t); redraw = true; }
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
        if (const int f = ui_.takeLocked(); f >= 0) {  // vai-se ver o Pro, e no fim volta-se ao projeto, onde se estava
            home::Want back{home::Want::Open, id_, shelf_.known(id_)["name"], 0, 0, 0};
            const Spot at{id_, session_.frame(), session_.layer(), session_.view()};
            if (leave(t)) { home_.offer(f, back); spot_ = at; }
            return true;
        }
        if (ui_.takeLeaving()) { leave(t); redraw = true; }
        if (ui_.seeking() && !finder_.busy()) { toHome_ = false; finder_.start(ui_.takeSeek()); }
        if (std::shared_ptr<media::Reel> reel = ui_.takeProject()) { if (leave(t)) make(std::move(reel), t); redraw = true; }
        return redraw;
    }
    /** Chegou um vídeo ou um ZIP de fora da app: abre-se noutro fio, e depois ou se pergunta para onde vai ou, na lista, faz-se um projeto. */
    void receive(media::Finder::Open how, int64_t t) {
        if (making() && !leave(t)) return;  // a cena 3D guarda-se e fecha-se: o ficheiro é para outra coisa
        if (finder_.busy() || ui_.waitingImport() || exporting()) { say(exporting() ? tr("Espera que acabe de exportar") : tr("Espera que acabe esta importação"), t); return; }
        finder_.start(std::move(how));
        toHome_ = atHome();
        if (atHome()) home_.busy(tr("A ler o ficheiro…")); else ui_.reading(session_);
    }
    /** Falta fazer algo já na próxima volta? */
    bool pressing() const { return exporting() || (atHome() && (job_.kind != home::Want::None || home_.moving())); }
    bool waiting() const { return ferry_.working() || account_.working() || finder_.busy() || covers_.working() || covering_.valid() || sending_.valid() || (making() && (workshop_.waiting() || saving_.valid() || stale())) || (atHome() && home_.waiting()); }

    // ---------- escrever ----------
    /** O campo onde se está a escrever, ou nulo. */
    typing::Field* typing() { return making() ? nullptr : atHome() ? home_.typing() : ui_.typing(); }
    void typed(const std::string& text, size_t caret, bool all) {
        if (making()) return;
        if (!atHome()) ui_.typed(session_, text, caret, all);
        else if (typing::Field* f = home_.typing()) f->receive(text, caret, all);
    }
    void endTyping() { if (making()) return; if (atHome()) home_.endTyping(); else ui_.endTyping(session_); }

    /** Guarda e volta à lista. Se não houver espaço para guardar, fica-se onde se está: nada se perde. */
    bool leave(int64_t t) {
        if (atHome()) return true;
        if (parting) parting();
        if (making()) {
            if (lesson_ >= 0) { endLesson(); return true; }
            workshop_.rest();
            if (!keep(true)) { workshop_.say(tr("Não foi possível guardar: liberta espaço no telemóvel"), t, 6000); return false; }
            shoot();
            workshop_.close();
            id_.clear();
            home_.show();
            return true;
        }
        ui_.rest(session_, t);
        if (session_.playing()) session_.play(false, t);
        session_.pointer(app::Cancel, 0, 0, 0, 0, t);
        if (lesson_ >= 0) { endLesson(); return true; }
        if (!session_.save(false)) {
            ui_.announce(tr("Não foi possível guardar: liberta espaço no telemóvel"), t, 6000);
            return false;
        }
        cover();
        ui_.part(session_);
        session_.close();
        id_.clear();
        ferry_.hint();
        home_.show();
        return true;
    }
    /** A app vai para trás: fica tudo no disco. */
    void pause(int64_t t) {
        if (atHome()) return;
        if (making()) { workshop_.rest(); if (lesson_ >= 0) return; if (stale()) shoot(); keep(true); return; }
        ui_.rest(session_, t);
        session_.pointer(app::Cancel, 0, 0, 0, 0, t);
        if (session_.playing()) session_.play(false, t);
        if (lesson_ >= 0) return;  // a folha de treino não se guarda
        const bool changed = session_.revision() != shot_;
        session_.save();
        if (changed) cover();
        shot_ = session_.revision();
        ferry_.hint();
    }
    /** O botão de voltar. false = sai-se da app. */
    bool back(int64_t t) {
        if (atHome()) return home_.back();
        if (making()) { if (!workshop_.back() && twice(t)) leave(t); return true; }
        if (!ui_.back(session_) && twice(t)) leave(t);
        return true;
    }
    /** No telemóvel, voltar com o gesto da beira fecha primeiro o que está aberto e só sai do projeto à segunda vez (pedido do dono em 01/01/2027:
     *  sair sem querer a meio de um traço). O projeto já está guardado; o aviso diz como sair. Nos testes sai-se à primeira. */
    bool askTwice = false;
    /** Espera pelas capas (para os testes). */
    void finish() { covers_.wait(); if (covering_.valid()) covering_.wait(); if (sending_.valid()) sending_.wait(); }

private:
    /** A sessão para a nuvem. Se acabou o prazo, pedi-la põe a conta a renová-la: pergunta-se outra vez daí a 2 segundos e, se não houver rede, cada vez com mais espaço. */
    std::string pass(int64_t t) {
        if (!ferry_.wired()) return {};
        if (t < passAt_ && t > passAt_ - 70000) return {};
        std::string s = account_.bearer();
        passAt_ = 0;
        if (s.empty()) passAt_ = t + std::min<int64_t>(60000, int64_t{2000} << std::min(passes_++, 5)); else passes_ = 0;
        return s;
    }
    /** A nuvem: diz-lhe quem está e que projeto está aberto, arruma o que chegou e conta o que se passou. true = é preciso voltar a desenhar. */
    bool sync(int64_t t) {
        const bool in = account_.signedIn();
        if (!in) { passAt_ = 0; passes_ = 0; }
        bool again = false;
        if (ferry_.tick(shelf_, in ? account_.user() : std::string(), in ? pass(t) : std::string(), id_)) { home_.stirred(); again = atHome(); }
        for (cloud::Ferry::News n; ferry_.take(&n);) {
            if (n.kind == cloud::Ferry::News::Arrived) {
                if (t - cameAt_ > 6000) came_ = 0;  // os que chegam de seguida contam-se juntos
                cameAt_ = t;
                ++came_;
                if (!home_.cloudy()) cloudSaid_ = came_ == 1 ? lang::with(tr("Chegou da nuvem: %"), {n.name}) : lang::with(tr("Chegaram da nuvem % projetos"), came_);
            }
            else if (n.kind == cloud::Ferry::News::Forked) cloudSaid_ = lang::with(tr("“%” mudou em dois sítios: ficaram as duas versões"), {n.name});
            else cloudSaid_ = lang::with(tr("“%” foi apagado noutro sítio e está nos apagados"), {n.name});
        }
        if (!cloudSaid_.empty() && atHome()) { home_.say(std::exchange(cloudSaid_, std::string()), t, 5000); again = true; }  // a meio de um desenho não se interrompe: diz-se ao voltar
        return again;
    }
    bool twice(int64_t t) {
        if (!askTwice || (warned_ >= 0 && t - warned_ <= kTwiceMs)) { warned_ = -1; return true; }
        warned_ = t;
        const std::string text = tr("Volta outra vez para sair do projeto");
        if (making()) workshop_.say(text, t, kTwiceMs); else ui_.announce(text, t, kTwiceMs);
        return false;
    }
    static constexpr int64_t kTwiceMs = 2500;
    int64_t warned_ = -1;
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
                else if (o == ui::Ui::Out::Png || o == ui::Ui::Out::Jpg) { const bool jpg = o == ui::Ui::Out::Jpg; const auto at = still(jpg ? "/foto.jpg" : "/foto.png", jpg ? ".jpg" : ".png"); to = std::make_unique<stills::Photo>(at.first, ui_.clearOut(), jpg, at.second); }
                else if (o == ui::Ui::Out::Gif) { const auto at = still("/imagem.gif", ".gif"); to = std::make_unique<stills::Gif>(at.first, ui_.clearOut(), at.second); }
                else { const auto at = still("/frames.zip", ".zip"); to = std::make_unique<stills::Sequence>(at.first, ui_.clearOut(), at.second); }
                const int side = ui_.exportHeight();
                if (ui_.studio().on() && ui_.studio().photo()) exporter_.photo(session_, ui_.studio().reel().film(), ui_.photoOut(), std::move(to));
                else if (ui_.studio().on()) exporter_.film(session_, ui_.studio().reel().film(), side, std::move(to), ui_.guidesOut(), ui_.exportRate);
                else exporter_.film(session_, side, std::move(to), ui_.guidesOut());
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
            ui_.exported(end != out::Exporter::End::Done ? tr("Não se conseguiu exportar") : sent_ == ui::Ui::Out::Film ? tr("Vídeo guardado na galeria") : sent_ == ui::Ui::Out::Png || sent_ == ui::Ui::Out::Jpg ? tr("Foto guardada na galeria") : sent_ == ui::Ui::Out::Gif ? tr("GIF guardado na galeria") : sent_ == ui::Ui::Out::Images ? tr("Imagens guardadas em Transferências") : tr("Projeto guardado em Transferências"), t);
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
        if (parting) parting();
        if (w.kind == home::Want::Learn) teach(w.lesson, t); else if (w.kind == home::Want::Open) open(w, t); else create(w, t);
        return true;
    }
    // ---------- as cenas 3D ----------
    /** A cena pronta a sair, com a animação, e as imagens dela em PNG. false = não tem nada. */
    static bool pack(const maker::Scene& s, world::World* w, std::vector<std::vector<uint8_t>>* images) {
        maker::Builder b;
        const auto is = b.make(s);
        if (is->world.nodes.empty()) return false;
        *w = is->world;
        maker::animate(s, b.who(), w);
        for (const auto& i : is->images) { stills::Png one; images->push_back(one.encode(i->rgba.data(), i->w, i->h, false)); }
        return true;
    }
    /** A cena guardada em [path], em GLB; vazio = não se consegue ler, ou não tem nada. */
    static std::vector<uint8_t> glbOf(const std::string& path) {
        maker::Scene s;
        maker::Eye e;
        world::World w;
        std::vector<std::vector<uint8_t>> images;
        if (!maker::load(path, &s, &e) || !pack(s, &w, &images)) return {};
        return glb::write(w, images);
    }
    void model(const home::Want& w, int64_t t) {
        maker::Scene s;
        maker::Eye e;
        if (w.kind == home::Want::Open) {
            if (w.sharing) { sendOut(w, t); return; }
            if (!maker::load(shelf_.scene(w.id), &s, &e)) { home_.say(lang::with(tr("Não foi possível abrir: %"), {tr("ficheiro ilegível")}), t, 6000); return; }
            id_ = w.id;
        } else {
            id_ = shelf_.reserve();
            if (id_.empty() || !maker::writeSafe(shelf_.scene(id_), maker::encode(s, e)) || !note(w.name, 0)) {
                home_.say(tr("Não foi possível criar o projeto: liberta espaço no telemóvel"), t, 6000);
                id_.clear();
                return;
            }
            shelf_.put(id_, home_.folder());
        }
        home_.settle();
        workshop_.open(std::move(s), e);
        kept_ = seen_ = workshop_.bench().revision();
        warnAt_ = 0;
    }
    /** A ficha: o nome e quantos objetos tem. */
    bool note(const std::string& name, size_t things) const {
        std::map<std::string, std::string> m = name.empty() ? shelf_.known(id_) : shelf::Shelf::birth(id_, name);
        m["w"] = "1920"; m["h"] = "1080"; m["frames"] = std::to_string(things);
        return pstore::Project::saveInfo(shelf_.file(id_), m);
    }
    bool stale() const { return making() && lesson_ < 0 && workshop_.bench().revision() != kept_; }
    /** Guarda a cena. [now]: espera-se por ela; senão escreve-se noutro fio. */
    bool keep(bool now) {
        if (saving_.valid()) { if (!saving_.get()) kept_ = 0; }
        if (!stale() && !now) return true;
        const uint64_t r = workshop_.bench().revision();
        note({}, workshop_.bench().scene().things.size());
        const std::string to = shelf_.scene(id_);
        if (now) { if (!maker::writeSafe(to, maker::encode(workshop_.bench().scene(), workshop_.eye()))) return false; kept_ = r; return true; }
        kept_ = r;
        saving_ = std::async(std::launch::async, [to, s = workshop_.bench().scene(), e = workshop_.eye()] { return maker::writeSafe(to, maker::encode(s, e)); });
        return true;
    }
    void shoot() {
        if (covering_.valid()) covering_.wait();
        covering_ = std::async(std::launch::async, [paint = workshop_.portrait(480, 270), to = shelf_.cover(id_)] {
            pool::solo();
            cover::Picture p;
            p.w = 480; p.h = 270; p.rgba = paint();
            return cover::save(to, p);
        });
    }
    /** Uma volta com uma cena aberta: guarda-se sozinha pouco depois de se parar de mexer. */
    bool tend(int64_t t) {
        bool redraw = workshop_.tick(t);
        if (lesson_ >= 0) if (const learn::Ask a = workshop_.takeLesson(); a != learn::Ask::None) {
            const int next = lesson_ + 1;
            leave(t);
            if (a == learn::Ask::Next) teach(next, t);
            return true;
        }
        if (workshop_.takeLeaving()) { leave(t); return true; }
        if (const int k = workshop_.takeFormat(); k >= 0) { sendOut(static_cast<modelout::Kind>(k), t); redraw = true; }
        if (saving_.valid() && saving_.wait_for(std::chrono::seconds(0)) == std::future_status::ready && !saving_.get()) {
            kept_ = 0;
            retry_ = t + 20000;
            workshop_.say(tr("Não foi possível guardar: liberta espaço no telemóvel"), t, 6000);
            redraw = true;
        }
        if (const uint64_t r = workshop_.bench().revision(); r != seen_) { seen_ = r; changed_ = t; }
        if (!saving_.valid() && stale() && !workshop_.busy() && t - changed_ > 1500 && t >= retry_) keep(false);
        return redraw;
    }
    /** A cena que está aberta para fora da app, no formato que se escolheu. */
    void sendOut(modelout::Kind kind, int64_t t) {
        if (!device || lesson_ >= 0) return;
        if (sending_.valid()) { workshop_.say(tr("A exportar…"), t); return; }
        if (!device->ready()) { workshop_.say(tr("Autoriza e volta a exportar"), t, 5000); return; }
        if (workshop_.bench().scene().things.empty()) { workshop_.say(tr("Ainda não há nada para exportar"), t); return; }
        workshop_.say(tr("A exportar…"), t, 60000);
        std::string called;
        for (const shelf::Card& c : shelf_.list()) if (c.id == id_) called = c.name;
        const char* const end = modelout::kInfo[static_cast<int>(kind)].end;
        sending_ = std::async(std::launch::async, [d = device, s = workshop_.bench().scene(), kind, at = device->room() + "/cena" + end, name = out::fileName(called) + end] {
            world::World w;
            std::vector<std::vector<uint8_t>> images;
            return pack(s, &w, &images) && modelout::save(w, images, kind, at) && d->keep(at, name);
        });
    }
    /** Uma cena para fora da app, em GLB. */
    void sendOut(const home::Want& w, int64_t t) {
        if (!device || sending_.valid()) return;
        if (!device->ready()) { home_.say(tr("Autoriza e volta a exportar"), t, 5000); return; }
        home_.busy(tr("A exportar…"));
        sending_ = std::async(std::launch::async, [d = device, from = shelf_.scene(w.id), at = device->room() + "/cena.glb", name = out::fileName(w.name) + ".glb"] {
            const std::vector<uint8_t> file = glbOf(from);
            return !file.empty() && maker::writeSafe(at, file) && d->keep(at, name);
        });
    }

    void open(const home::Want& w, int64_t t) {
        if (w.solid) { model(w, t); return; }
        if (!session_.open(shelf_.file(w.id), shelf_.known(w.id))) {
            home_.say(lang::with(tr("Não foi possível abrir: %"), {lang::reason(session_.rescued().err.empty() ? session_.error() : session_.rescued().err)}), t, 6000);
            return;
        }
        enter(w.id);
        if (const Spot at = std::exchange(spot_, Spot{}); at.id == w.id) { session_.setFrame(at.frame); session_.setLayer(at.layer); session_.setView(at.view); }
        if (w.sharing) ui_.askExport(session_);
        if (session_.rescued().ok) ui_.announce(session_.rescued().text(), t, 9000);
    }
    /** Uma folha de treino, à parte dos projetos: deita-se fora no fim. */
    void teach(int lesson, int64_t t) {
        const learn::Lesson* l = learn::find(lesson);
        if (!l) return;
        if (learn::solid(l->paper)) {
            home_.settle();
            id_.clear();
            lesson_ = lesson;
            workshop_.teach(lesson);
            return;
        }
        practice_ = practices_ + "/" + std::to_string(pfile::freshLineage());  // cada uma na sua pasta: a anterior apaga-se quando puder ser
        ::mkdir(practice_.c_str(), 0700);
        std::map<std::string, std::string> about = shelf::Shelf::birth("", tr("Treino"));
        if (l->paper == learn::Paper::Photo) about["sector"] = "photo";
        if (!session_.create(practice_ + "/projeto.studio", 1280, 720, 12, about, l->paper == learn::Paper::Parts)) { home_.say(tr("Não foi possível abrir a folha de treino: liberta espaço no telemóvel"), t, 6000); forget(); return; }
        enter("");
        lesson_ = lesson;
        ui_.teach(session_, lesson);
    }
    void endLesson() {
        const learn::Lesson* l = learn::find(lesson_);
        if (making()) {
            if (l && workshop_.coach().learned()) home_.learned(l->id);
            workshop_.close();
            lesson_ = -1;
            greeting_ = false;
            home_.teach();
            return;
        }
        if (l && ui_.coach().learned()) home_.learned(l->id);
        ui_.unteach(session_);
        ui_.enter(session_);
        session_.close();
        forget();
        lesson_ = -1;
        id_.clear();
        if (std::exchange(greeting_, false)) home_.show(); else home_.teach();
    }
    /** A capa de um projeto; a de um vídeo é uma imagem dele, a um quarto do caminho. */
    void cover() {
        if (!ui::Ui::cutting(session_)) { covers_.shoot(session_, shelf_.cover(id_)); return; }
        if (covering_.valid()) covering_.wait();
        const field::Field f = ui_.studio().screen(session_);
        const auto& reel = ui_.studio().reel();
        const film::Trimmed& cut = reel.film().cut;  // uma fotografia cortada: a capa é o que ficou
        const float fw = cut.on ? cut.w : static_cast<float>(f.fw), fh = cut.on ? cut.h : static_cast<float>(f.fh), k = 480.f / std::max(fw, fh);
        const int w = std::max(1, static_cast<int>(fw * k)), h = std::max(1, static_cast<int>(fh * k));
        auto shot = std::make_shared<cover::Shot>(cover::shotOf(session_, reel.scene(session_, ui_.studio().photo() ? 0 : reel.length() / 4, Xform::around(0, 0, k, 0).after(cut.out())), true));
        covering_ = std::async(std::launch::async, [shot, w, h, to = shelf_.cover(id_)] {
            cover::Picture p;
            p.w = w; p.h = h; p.rgba.assign(static_cast<size_t>(w) * h * 4, 255);
            for (size_t i = 0; i < p.rgba.size(); ++i) if (i % 4 != 3) p.rgba[i] = 0;
            cover::paintFilm(*shot, p.rgba.data(), w * 4, w, h);
            return cover::save(to, p);
        });
    }
    void forget() const { safety::keeper().discard(practice_); }
    void create(const home::Want& w, int64_t t) {
        if (w.solid) { model(w, t); return; }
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
    /** Um vídeo novo do setor de edição: o formato é o do primeiro que se escolheu, e tudo o que se escolheu entra na linha do tempo. */
    void film(const media::Reel& first, home::Haul haul, int64_t t) {
        const auto sheet = haul.photo ? intake::sheetFor(first.w, first.h) : intake::sheetFor(first.w, first.h, 1080, 2560);  // uma fotografia fica com os píxeis que tem
        const std::string name = shelf_.freeName(haul.photo ? tr("Foto") : tr("Vídeo")), id = shelf_.reserve();  // por esta ordem: ver os nomes deita fora as pastas vazias
        std::map<std::string, std::string> about = shelf::Shelf::birth(id, name);
        about["sector"] = haul.photo ? "photo" : "video";
        const int fps = first.video() ? std::max(24, std::min(60, first.fps())) : 30;
        if (id.empty() || !session_.create(shelf_.file(id), sheet.first, sheet.second, fps, about)) {
            home_.say(tr("Não foi possível criar o projeto: liberta espaço no telemóvel"), t, 6000);
            return;
        }
        shelf_.put(id, home_.folder());
        enter(id);
        ui_.gather(session_, std::move(haul.films), std::move(haul.images));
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
    void say(const std::string& text, int64_t t) { if (making()) workshop_.say(text, t, 4000); else if (atHome()) home_.say(text, t, 4000); else ui_.announce(text, t, 4000); }
    void enter(const std::string& id) {
        home_.settle();
        id_ = id;
        shot_ = session_.revision();
        warnAt_ = 0;
        session_.setOutside(tones::colors(ui_.tone).around);
        ui_.enter(session_);
        if (lesson_ < 0 && !id.empty() && session_.puppet()) ui_.wake();
        if (ui::Ui::cutting(session_)) ui_.openStudio(session_, 0);  // um vídeo do setor de edição abre logo no Studio
    }

    app::Session& session_;
    ui::Ui& ui_;
    media::Finder finder_;
    out::Exporter exporter_;
    ui::Ui::Out sent_ = ui::Ui::Out::None;  // o que se está a exportar
    int64_t told_ = 0;    // quando se disse à interface quanto falta
    pro::Account account_;
    home::Haul haul_;      // o que se escolheu para um vídeo novo
    bool toHome_ = false;  // o que se está a ler é para um projeto novo, pedido na lista
    shelf::Shelf shelf_;
    home::Home home_;
    cover::Studio covers_;
    ui::workshop::Workshop workshop_;
    std::future<bool> saving_, covering_, sending_;  // guardar uma cena 3D, a capa dela, e mandá-la para fora
    uint64_t kept_ = 0, seen_ = 0;                   // a revisão que está no disco, e a última que se viu
    int64_t changed_ = 0, retry_ = 0;
    home::Want job_;
    struct Spot { std::string id; int frame = 0, layer = 0; app::ViewState view{}; };
    Spot spot_;  // onde se estava no projeto que se deixou para ver o Pro
    bool shown_ = false;
    std::string id_;
    cloud::Ferry ferry_;
    int came_ = 0, passes_ = 0;
    int64_t passAt_ = 0;  // não se volta a pedir a sessão antes de
    int64_t cameAt_ = -100000;
    std::string cloudSaid_;  // o que a nuvem fez a meio de um desenho, para dizer ao voltar
    uint64_t shot_ = 0;
    int64_t warnAt_ = 0;
    std::string practices_, practice_;  // a pasta das folhas de treino e a que está aberta
    std::string welcomed_;  // a marca de que já se deram as boas-vindas; vazio = já não há nada a ver
    bool greeting_ = false; // está-se nelas
    int lesson_ = -1;       // a lição aberta; -1 = é um projeto a sério
};

}  // namespace studio::desk
