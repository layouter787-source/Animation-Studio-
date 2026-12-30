// A estante: onde vivem os projetos. Cada um tem a sua pasta, com o ficheiro, a cópia de segurança, a ficha (.info) e a capa:
//   <raiz>/projetos/<id>/projeto.studio
// Uma pasta de projetos é um ficheiro <raiz>/pastas/<id> com o nome dela; cada projeto diz em que pasta está (<raiz>/projetos/<id>/pasta).
// Apagar é mudar a pasta para <raiz>/apagados: recupera-se durante 30 dias.
#pragma once
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "studio_lang.hpp"
#include "studio_clip.hpp"
#include "studio_field.hpp"
#include "studio_pstore.hpp"
#include "studio_rescue.hpp"

namespace studio::shelf {

constexpr int kTrashDays = 30;
constexpr int kMinSide = 64, kMaxSide = 4096, kMaxFps = 60;

struct Card {
    std::string id, name;
    int w = 1920, h = 1080, fps = 12, frames = 1;
    int64_t touched = 0;  // quando se mexeu nele pela última vez (segundos)
    int64_t order = 0;    // o mesmo, com mais precisão, para ordenar
    int64_t deleted = 0;  // quando foi apagado
    uint64_t bytes = 0;
    std::string folder;  // a pasta onde está; vazio = nenhuma
    bool solid = false;  // é uma cena 3D; [frames] diz quantos objetos tem
    bool cut = false, photo = false;    // é um vídeo do setor de edição: abre logo no Studio
};
/** Uma pasta de projetos. */
struct Folder { std::string id, name; int64_t made = 0; };

/** "há 5 min", "ontem", "12/03/2026". */
inline std::string ago(int64_t then, int64_t now) {
    const int64_t s = now - then;
    if (s < 60) return tr("agora mesmo");
    if (s < 3600) return lang::with(tr("há % min"), s / 60);
    if (s < 86400) return lang::with(tr("há % h"), s / 3600);
    if (s < 2 * 86400) return tr("ontem");
    if (s < 7 * 86400) return lang::with(tr("há % dias"), s / 86400);
    const std::time_t t = static_cast<std::time_t>(then);
    std::tm d{};
    ::localtime_r(&t, &d);
    char text[48];
    std::snprintf(text, sizeof text, "%02d/%02d/%04d", d.tm_mday, d.tm_mon + 1, d.tm_year + 1900);
    return text;
}

/** "340 MB", "1,4 GB". */
inline std::string weight(uint64_t bytes) {
    const uint64_t mb = (bytes + 500000) / 1000000;
    if (mb < 1000) return std::to_string(std::max<uint64_t>(1, mb)) + " MB";
    return std::to_string(mb / 1000) + tr(",") + std::to_string(mb % 1000 / 100) + " GB";
}

class Shelf {
public:
    /** [root]: a pasta da aplicação. Arruma o que versões anteriores deixaram e esvazia o que foi apagado há muito. */
    explicit Shelf(std::string root) : root_(std::move(root)) {
        ::mkdir((root_ + "/projetos").c_str(), 0700);
        ::mkdir((root_ + "/apagados").c_str(), 0700);
        ::mkdir((root_ + "/pastas").c_str(), 0700);
        adopt();
        purge(static_cast<int64_t>(std::time(nullptr)));
        for (const std::string& id : names(root_ + "/projetos")) safety::keeper().tidy(file(id));
    }

    std::string folder(const std::string& id) const { return root_ + "/projetos/" + id; }
    std::string file(const std::string& id) const { return folder(id) + "/projeto.studio"; }
    /** Um projeto do setor 3D guarda-se aqui, em vez de no [file] (studio_maker.hpp). */
    std::string scene(const std::string& id) const { return folder(id) + "/cena.3d"; }
    bool solid(const std::string& id) const { return isSolid(folder(id)); }
    /** A imagem de referência, se houver. */
    std::string reference(const std::string& id) const { return folder(id) + "/referencia.img"; }
    std::string cover(const std::string& id, bool deleted = false) const { return (deleted ? bin(id) : folder(id)) + "/capa.img"; }

    /** Quantos bytes livres há no disco (-1 = não se sabe). */
    int64_t room() const {
        struct statvfs s{};
        return statvfs(root_.c_str(), &s) == 0 ? static_cast<int64_t>(s.f_bavail) * static_cast<int64_t>(s.f_frsize) : -1;
    }
    /** Os projetos, do que se mexeu há menos tempo para o mais antigo. */
    std::vector<Card> list() const { return read(root_ + "/projetos", false); }
    /** Os apagados, do último para o primeiro. */
    std::vector<Card> trash() const { return read(root_ + "/apagados", true); }

    /** Um lugar novo para um projeto; devolve o id (vazio = não foi possível). */
    std::string reserve() const {
        for (int k = 0; k < 50; ++k) {
            char id[40];
            std::snprintf(id, sizeof id, "p%llx-%04x", static_cast<unsigned long long>(std::time(nullptr)), pfile::freshLineage() & 0xFFFFu);
            if (::mkdir(folder(id).c_str(), 0700) == 0) return id;
            if (errno != EEXIST) return {};
        }
        return {};
    }
    /** Os dados com que nasce um projeto ([app::Session::create]). */
    static std::map<std::string, std::string> birth(const std::string& id, const std::string& name) {
        return {{"id", id}, {"name", name}, {"created", std::to_string(static_cast<long long>(std::time(nullptr)))}};
    }
    /** O que a ficha sabe do projeto, para o caso de o ficheiro o ter perdido. */
    std::map<std::string, std::string> known(const std::string& id) const {
        std::map<std::string, std::string> m;
        pstore::Project::readInfo(file(id), &m);
        m.erase("frames");
        m["id"] = id;
        return m;
    }
    /** "Projeto 4": o primeiro número livre. */
    std::string freeName(const std::string& base = tr("Projeto")) const {
        const std::vector<Card> all = list();
        for (int n = 1;; ++n) {
            const std::string name = base + " " + std::to_string(n);
            if (std::none_of(all.begin(), all.end(), [&](const Card& c) { return c.name == name; })) return name;
        }
    }

    /** Muda o nome (no ficheiro e na ficha). O projeto tem de estar fechado. */
    bool rename(const std::string& id, const std::string& name) const { return label(folder(id), {{"id", id}, {"name", name}}); }

    /** Faz outro igual; devolve o id (vazio = sem espaço). */
    std::string duplicate(const std::string& id, const std::string& name) const {
        safety::keeper().settle(file(id));
        const std::string twin = reserve();
        if (twin.empty()) return {};
        // sem ficheiro (ficou só a cópia, à espera de ser recuperado) copia-se o que houver
        const std::string from = exists(file(id)) ? file(id) : safety::copyOf(file(id));
        safety::copyFile(file(id) + ".info", file(twin) + ".info");
        safety::copyFile(cover(id), cover(twin));
        put(twin, inside(folder(id)));
        if (exists(reference(id))) safety::copyFile(reference(id), reference(twin));
        if (solid(id)) {
            const std::string at = exists(scene(id)) ? scene(id) : scene(id) + ".antes";
            if (safety::copyFile(at, scene(twin)) && label(folder(twin), {{"id", twin}, {"name", name}})) return twin;
            wipe(folder(twin));
            return {};
        }
        bool all = true;
        for (const std::string& v : clip::filesIn(folder(id))) all = all && safety::copyFile(folder(id) + "/" + v, folder(twin) + "/" + v);
        if (all && safety::copyFile(from, file(twin)) && label(folder(twin), {{"id", twin}, {"name", name}})) return twin;
        wipe(folder(twin));
        return {};
    }

    // ---------- pastas ----------

    /** As pastas, da mais nova para a mais velha. */
    std::vector<Folder> folders() const {
        std::vector<Folder> out;
        for (const std::string& id : names(root_ + "/pastas")) {
            struct stat st{};
            if (id.find('.') != std::string::npos || ::stat(group(id).c_str(), &st) != 0) continue;  // com ponto: uma gravação que ficou a meio
            out.push_back({id, line(group(id)), static_cast<int64_t>(std::strtoull(id.c_str() + 1, nullptr, 16))});
            if (out.back().name.empty()) out.back().name = tr("Pasta");
        }
        std::sort(out.begin(), out.end(), [](const Folder& a, const Folder& b) { return a.made != b.made ? a.made > b.made : a.id > b.id; });
        return out;
    }
    /** Uma pasta nova, vazia; devolve o id (vazio = não foi possível). */
    std::string makeFolder(const std::string& name) const {
        for (int k = 0; k < 50; ++k) {
            char id[40];
            std::snprintf(id, sizeof id, "f%llx-%04x", static_cast<unsigned long long>(std::time(nullptr)), pfile::freshLineage() & 0xFFFFu);
            if (exists(group(id))) continue;
            return renameFolder(id, name) ? id : std::string();
        }
        return {};
    }
    bool renameFolder(const std::string& id, const std::string& name) const { return good(id) && note(group(id), name); }
    /** Tira a pasta. Os projetos que lá estão não se apagam: ficam fora dela. */
    bool dropFolder(const std::string& id) const { return good(id) && std::remove(group(id).c_str()) == 0; }
    /** Muda um projeto para uma pasta; vazio = para fora. */
    bool put(const std::string& project, const std::string& to) const {
        const std::string path = folder(project) + "/pasta";
        if (to.empty()) return std::remove(path.c_str()) == 0 || errno == ENOENT;
        return good(to) && exists(group(to)) && note(path, to);
    }
    /** "Pasta 2": o primeiro número livre. */
    std::string freeFolder() const {
        const std::vector<Folder> all = folders();
        for (int n = 1;; ++n) {
            const std::string name = lang::with(tr("Pasta %"), n);
            if (std::none_of(all.begin(), all.end(), [&](const Folder& f) { return f.name == name; })) return name;
        }
    }

    /** Põe de lado: sai da lista mas continua inteiro. */
    bool discard(const std::string& id) const {
        safety::keeper().settle(file(id));
        if (std::rename(folder(id).c_str(), bin(id).c_str()) != 0) return false;
        if (std::FILE* f = std::fopen((bin(id) + "/apagado").c_str(), "w")) {
            std::fprintf(f, "%lld\n", static_cast<long long>(std::time(nullptr)));
            std::fclose(f);
        }
        return true;
    }
    bool restore(const std::string& id) const {
        if (std::rename(bin(id).c_str(), folder(id).c_str()) != 0) return false;
        std::remove((folder(id) + "/apagado").c_str());
        return true;
    }
    /** Agora sim, para sempre. Só para o que já está nos apagados. */
    bool destroy(const std::string& id) const { return !id.empty() && id.find('/') == std::string::npos && id[0] != '.' && wipe(bin(id)); }

    /** Apaga de vez o que está nos apagados há mais de [kTrashDays] dias. */
    void purge(int64_t now) const {
        for (const Card& c : trash()) if (c.deleted > 0 && now - c.deleted > int64_t{kTrashDays} * 86400) destroy(c.id);
    }

private:
    std::string bin(const std::string& id) const { return root_ + "/apagados/" + id; }
    std::string group(const std::string& id) const { return root_ + "/pastas/" + id; }
    static bool good(const std::string& id) { return !id.empty() && id.find_first_of("/.") == std::string::npos; }
    static std::string inside(const std::string& dir) { return line(dir + "/pasta"); }
    /** Um ficheiro com uma só linha. */
    static std::string line(const std::string& path) {
        std::string s;
        if (std::FILE* f = std::fopen(path.c_str(), "r")) {
            char text[256];
            s.assign(text, std::fread(text, 1, sizeof text, f));
            std::fclose(f);
        }
        return s.substr(0, s.find('\n'));
    }
    /** Escreve-se ao lado e troca-se: nunca fica a meio. */
    static bool note(const std::string& path, const std::string& text) {
        const std::string fresh = path + ".novo";
        std::FILE* f = std::fopen(fresh.c_str(), "w");
        if (!f) return false;
        bool ok = std::fprintf(f, "%s\n", text.c_str()) > 0 && std::fflush(f) == 0 && ::fsync(::fileno(f)) == 0;
        ok = std::fclose(f) == 0 && ok;
        if (ok && std::rename(fresh.c_str(), path.c_str()) == 0) return true;
        std::remove(fresh.c_str());
        return false;
    }
    static bool isSolid(const std::string& dir) { return exists(dir + "/cena.3d") || exists(dir + "/cena.3d.antes"); }
    static bool exists(const std::string& p) { struct stat st{}; return ::stat(p.c_str(), &st) == 0; }

    static std::vector<std::string> names(const std::string& dir) {
        std::vector<std::string> out;
        if (DIR* d = ::opendir(dir.c_str())) {
            while (const dirent* e = ::readdir(d)) if (e->d_name[0] != '.') out.push_back(e->d_name);
            ::closedir(d);
        }
        return out;
    }
    static bool wipe(const std::string& dir) {
        for (const std::string& n : names(dir)) std::remove((dir + "/" + n).c_str());
        return ::rmdir(dir.c_str()) == 0;
    }

    static std::vector<Card> read(const std::string& dir, bool deleted) {
        std::vector<Card> out;
        for (const std::string& id : names(dir)) {
            const std::string path = dir + "/" + id + "/projeto.studio";
            const bool drawn = rescue::possible(path), solid = !drawn && isSolid(dir + "/" + id);
            if (!drawn && !solid) {  // uma pasta que não chegou a ter projeto (só se tira se estiver vazia)
                if (!deleted) ::rmdir((dir + "/" + id).c_str());
                continue;
            }
            Card c;
            c.id = id;
            c.solid = solid;
            c.folder = inside(dir + "/" + id);
            std::map<std::string, std::string> m;
            pstore::Project::readInfo(path, &m);
            auto number = [&](const char* k, int d, int lo, int hi) {
                const auto it = m.find(k);
                const int v = it == m.end() ? d : std::atoi(it->second.c_str());
                return v >= lo && v <= hi ? v : d;
            };
            c.name = m.count("name") && !m["name"].empty() ? m["name"] : tr("Sem nome");
            c.w = number("w", 1920, 1, 1 << 16);
            c.h = number("h", 1080, 1, 1 << 16);
            const field::Field frame = field::fromMeta(m, c.w, c.h);  // numa folha de animação o que conta é o quadro
            c.w = frame.fw; c.h = frame.fh;
            c.cut = m["sector"] == "video";
            c.photo = m["sector"] == "photo";
            c.fps = number("fps", 12, 1, 240);
            c.frames = number("frames", 1, 1, 1 << 30);
            struct stat st{};
            const std::string own = dir + "/" + id + "/cena.3d";
            if (solid ? ::stat(own.c_str(), &st) == 0 || ::stat((own + ".antes").c_str(), &st) == 0 : ::stat(path.c_str(), &st) == 0 || ::stat(safety::copyOf(path).c_str(), &st) == 0) {
                c.touched = static_cast<int64_t>(st.st_mtime);
                c.order = static_cast<int64_t>(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec;
            }
            for (const std::string& n : names(dir + "/" + id)) if (::stat((dir + "/" + id + "/" + n).c_str(), &st) == 0) c.bytes += static_cast<uint64_t>(st.st_size);  // tudo: vídeos, cópias, capa
            if (deleted) {
                long long when = 0;
                if (std::FILE* f = std::fopen((dir + "/" + id + "/apagado").c_str(), "r")) {
                    if (std::fscanf(f, "%lld", &when) != 1) when = 0;
                    std::fclose(f);
                }
                c.deleted = static_cast<int64_t>(when);
            }
            out.push_back(std::move(c));
        }
        std::sort(out.begin(), out.end(), [&](const Card& a, const Card& b) {
            const int64_t x = deleted ? a.deleted : a.order, y = deleted ? b.deleted : b.order;
            return x != y ? x > y : a.id > b.id;
        });
        return out;
    }

    /** Escreve estes dados num projeto fechado, sem o abrir todo. Se o ficheiro estiver estragado, ficam só na ficha. */
    static bool label(const std::string& dir, const std::map<std::string, std::string>& what) {
        const std::string path = dir + "/projeto.studio";
        safety::keeper().settle(path);
        pfile::Journal j;
        if (exists(path) && j.open(path, false) && j.writable()) {
            pdoc::Doc d;
            std::vector<uint8_t> v;
            if (j.read(pfile::Meta, 0, &v)) pdoc::decodeMeta(v, &d);
            for (const auto& kv : what) d.meta[kv.first] = kv.second;
            j.put(pfile::Meta, 0, pdoc::encodeMeta(d));
            if (!j.commit()) return false;
        }
        std::map<std::string, std::string> m;
        pstore::Project::readInfo(path, &m);
        for (const auto& kv : what) m[kv.first] = kv.second;
        return pstore::Project::saveInfo(path, m);
    }

    /** O projeto único das versões anteriores passa a ser o primeiro da estante; o que ficou como danificado também entra. */
    void adopt() const {
        const std::string old = root_ + "/projeto.studio", broken = "projeto.studio.danificado-";
        auto take = [&](const std::string& from, const std::string& name) {
            const std::string id = reserve();
            if (id.empty()) return;
            if (std::rename(from.c_str(), file(id).c_str()) != 0) { ::rmdir(folder(id).c_str()); return; }
            for (const char* more : {".info", ".bak", ".copia"}) std::rename((from + more).c_str(), (file(id) + more).c_str());
            label(folder(id), {{"id", id}, {"name", name}});
        };
        if (exists(old)) take(old, tr("Projeto 1"));
        for (const std::string& n : names(root_)) if (n.compare(0, broken.size(), broken) == 0) take(root_ + "/" + n, tr("Projeto por recuperar"));
    }

    std::string root_;
};

}  // namespace studio::shelf
