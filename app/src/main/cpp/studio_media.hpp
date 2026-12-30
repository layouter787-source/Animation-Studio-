// As imagens e os vídeos do telemóvel, vistos pela app: o que há, as amostras e o ficheiro de cada um; e o que se importa inteiro (vídeo, ZIP). Quem as vai buscar é uma [Source] (no Android,
// studio_gallery.hpp); aqui está o que a interface usa e o fio que lê o que se escolheu, sem nunca parar o ecrã.
#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "studio_clip.hpp"
#include "studio_intake.hpp"
#include "studio_photo.hpp"
#include "studio_zip.hpp"

namespace studio::media {

/** [ms]: quanto dura um vídeo; -1 = é uma imagem. */
struct Entry { int64_t id = 0; std::string name; int64_t date = 0, ms = -1; };
struct Thumb { int w = 0, h = 0; std::vector<uint8_t> rgba; };
using List = std::shared_ptr<const std::vector<Entry>>;

class Source {
public:
    virtual ~Source() = default;
    /** Pode ver as imagens? Se não, [ask] mostra o pedido do Android. */
    virtual bool allowed() = 0;
    virtual void ask() = 0;
    /** Mostra os ficheiros do telemóvel (para partilhar um ZIP com a app). */
    virtual void browse() = 0;
    enum class Choice : int { Waiting, Made, Broken };
    /** Abre a galeria do próprio telemóvel por cima da app ([image]: uma só imagem). false = este Android não a tem. É preciso ter [allowed]. */
    virtual bool pick(bool image) { (void)image; return false; }
    /** O mesmo, com as imagens que se quiser e nenhum vídeo. */
    virtual bool pickStills() { return pick(false); }
    /** O que lá se escolheu (vazio = nada). Broken: afinal não abriu. */
    virtual Choice picked(std::vector<Entry>* out) { (void)out; return Choice::Broken; }
    /** Volta a ler a lista, noutro fio. */
    virtual void refresh() = 0;
    /** A última lista lida, da mais nova para a mais velha; nula enquanto não há. */
    virtual List list() = 0;
    /** A amostra de uma imagem; nula enquanto se faz (pede-se só por perguntar). */
    virtual std::shared_ptr<const Thumb> thumb(int64_t id) = 0;
    /** Há coisas novas desde a última pergunta? */
    virtual bool news() = 0;
    /** O ficheiro, tal como é. Espera por ele: chama-se noutro fio. */
    virtual bool read(int64_t id, std::vector<uint8_t>* file) = 0;
    // ---------- sons ----------
    /** Pode ver os sons do telemóvel? */
    virtual bool soundsAllowed() { return false; }
    virtual void askSounds() {}
    /** Pode ouvir pelo microfone? */
    virtual bool voiceAllowed() { return true; }
    virtual void askVoice() {}
    /** Abre os ficheiros do próprio telemóvel, só com os sons; o que se escolheu vem por [picked]. false = este Android não os tem. */
    virtual bool pickSound() { return false; }
    /** Volta a ler a lista dos sons, noutro fio; [news] avisa. */
    virtual void refreshSounds() {}
    /** Do mais novo para o mais velho; nula enquanto não há. [Entry::ms]: quanto dura. */
    virtual List sounds() { return nullptr; }
    /** O ficheiro de um som, tal como é. Espera por ele. */
    virtual bool readSound(int64_t id, std::vector<uint8_t>* file) { (void)id; (void)file; return false; }
    /** Abre um vídeo para se lerem as imagens dele; nulo se não se consegue. Também espera. */
    virtual std::shared_ptr<class Reel> video(const Entry& e) = 0;
    /** Copia um vídeo inteiro para [path], se couber em [room] bytes. [part]: quanto já foi, em milésimos. Demora. */
    virtual bool fetch(const Entry& e, const std::string& path, int64_t room, std::atomic<int>* part, const std::atomic<bool>& quit) { (void)e; (void)path; (void)room; (void)part; (void)quit; return false; }
};

/**
 * Os endereços com que os ficheiros do Android podem entregar um som que está no telemóvel: conforme a pasta por onde se chegou a ele (Áudio,
 * Transferências, o armazenamento, um cartão), o mesmo ficheiro tem outro endereço. [path]: o caminho dele no disco.
 */
inline std::vector<std::string> addresses(int64_t id, const std::string& path) {
    const auto document = [](const char* who, const std::string& name) {
        std::string s = std::string("content://com.android.") + who + ".documents/document/";
        for (const char ch : name) {
            const auto c = static_cast<unsigned char>(ch);
            if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c && std::strchr("_-!.~'()*", c))) { s += ch; continue; }
            char hex[4];
            std::snprintf(hex, sizeof hex, "%%%02X", c);
            s += hex;
        }
        return s;
    };
    const std::string n = std::to_string(id), storage = "/storage/";
    std::vector<std::string> all{document("providers.media", "audio:" + n), document("providers.downloads", "msf:" + n)};
    if (path.compare(0, storage.size(), storage) != 0) return all;
    all.push_back(document("providers.downloads", "raw:" + path));
    size_t at = path.find('/', storage.size());
    std::string volume = path.substr(storage.size(), at == std::string::npos ? at : at - storage.size());
    if (volume == "emulated" && at != std::string::npos) { at = path.find('/', at + 1); volume = "primary"; }  // /storage/emulated/0/...
    if (at != std::string::npos) all.push_back(document("externalstorage", volume + ":" + path.substr(at + 1)));
    return all;
}

/** Uma imagem pronta a pôr na folha. [hold]: quantos frames dura. */
struct Loaded {
    std::vector<uint8_t> file;
    png::Image img;
    int w = 0, h = 0, hold = 1;
    bool ok = false;
    /** O [file] já cá está: abre-o. */
    bool open() {
        if (!photo::open(file.data(), file.size(), &img)) return false;
        w = img.w; h = img.h;
        return true;
    }
};

/** Lê o que se escolheu, por ordem. Tem no máximo [kAhead] prontas à espera: uma sequência grande não enche a memória. */
class Loader {
public:
    static constexpr size_t kAhead = 3;
    struct Want { int64_t id = 0; int hold = 1; };
    /** Lê uma; corre no fio do Loader, sempre pela ordem pedida. */
    using Make = std::function<bool(int64_t id, Loaded* out)>;
    ~Loader() { stop(); }
    void start(Make make, std::vector<Want> what) {
        stop();
        quit_ = false;
        total_ = what.size();
        taken_ = 0;
        thread_ = std::thread([this, make = std::move(make), what = std::move(what)] {
            for (const Want& w : what) {
                Loaded l;
                l.hold = w.hold;
                l.ok = !quit_ && make(w.id, &l);
                if (!l.ok) std::vector<uint8_t>().swap(l.file);
                std::unique_lock<std::mutex> g(m_);
                room_.wait(g, [&] { return quit_ || ready_.size() < kAhead; });
                if (quit_) return;
                ready_.push_back(std::move(l));
            }
        });
    }
    void stop() {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; }
        room_.notify_all();
        if (thread_.joinable()) thread_.join();
        ready_.clear();
        total_ = taken_ = 0;
    }
    bool active() const { return total_ > 0; }
    bool finished() const { return total_ > 0 && taken_ == total_; }
    size_t total() const { return total_; }
    size_t taken() const { return taken_; }
    bool take(Loaded* l) {
        std::lock_guard<std::mutex> g(m_);
        if (ready_.empty()) return false;
        *l = std::move(ready_.front());
        ready_.pop_front();
        ++taken_;
        room_.notify_all();
        return true;
    }

private:
    std::thread thread_;
    std::mutex m_;
    std::condition_variable room_;
    std::deque<Loaded> ready_;
    std::atomic<bool> quit_{false};
    size_t total_ = 0, taken_ = 0;
};

/** Uma sequência que se importa inteira: um vídeo, ou as imagens de um ZIP. */
class Reel {
public:
    virtual ~Reel() = default;
    std::string name;
    int w = 0, h = 0;
    std::vector<int64_t> times;  // vídeo: o instante de cada imagem (us, por ordem)
    size_t count = 0;            // ZIP: quantas imagens
    std::string project;         // ZIP que é um projeto exportado: o ficheiro dele, já cá fora
    std::vector<std::string> videos;  // e os vídeos que vieram com ele, em [project] + "." + nome
    /** Lê a imagem [i]; pedem-se por ordem, saltando algumas. */
    virtual bool load(size_t i, Loaded* out) = 0;
    /** O som, num ficheiro só dele. [late]: quantos microssegundos começa depois da primeira imagem. false = não tem, ou não se conseguiu tirar ([late] = sound::kUnread). */
    virtual bool sound(std::vector<uint8_t>* file, int64_t* late) { (void)file; (void)late; return false; }
    /** É só um som? */
    virtual bool tune() const { return false; }
    /** É um cenário 3D (studio_space.hpp)? */
    virtual bool space() const { return false; }

    bool video() const { return !times.empty(); }
    /** A velocidade de um projeto feito só para isto. */
    int fps() const { return video() ? intake::fpsFor(times) : 12; }
    /** As imagens que se veem a [rate] frames por segundo, e quantos frames dura cada uma. */
    std::vector<Loader::Want> plan(int rate) const {
        std::vector<Loader::Want> out;
        if (!video()) { for (size_t i = 0; i < count; ++i) out.push_back({static_cast<int64_t>(i), 1}); return out; }
        for (const int i : intake::framesOf(times, rate)) if (!out.empty() && out.back().id == i) ++out.back().hold; else out.push_back({i, 1});
        return out;
    }
};

/** As imagens de um ZIP, uma por frame, pela ordem dos nomes. O ficheiro é uma cópia nossa: apaga-se no fim. */
class ZipReel : public Reel {
public:
    static constexpr const char* kProject = "projeto.studio";  // o que está num projeto exportado
    ~ZipReel() override { std::remove(path_.c_str()); if (project.empty()) return; std::remove(project.c_str()); for (const std::string& v : videos) std::remove((project + "." + v).c_str()); }
    static std::shared_ptr<Reel> open(const std::string& path, const std::string& name) {
        auto r = std::make_shared<ZipReel>();
        r->path_ = path;
        r->name = name;
        if (!r->zip_.open(path)) return nullptr;
        for (const zip::Entry& e : r->zip_.list()) {
            const size_t slash = e.name.rfind('/');
            if ((slash == std::string::npos ? e.name : e.name.substr(slash + 1)) != kProject) continue;
            const std::string own = path + ".studio";
            if (!r->zip_.extract(e, own)) return nullptr;
            r->project = own;
            for (const zip::Entry& v : r->zip_.list()) {
                const size_t cut = v.name.rfind('/');
                const std::string leaf = cut == std::string::npos ? v.name : v.name.substr(cut + 1);
                if (clip::numberOf(leaf) >= 0 && std::find(r->videos.begin(), r->videos.end(), leaf) == r->videos.end() && r->zip_.extract(v, own + "." + leaf)) r->videos.push_back(leaf);
            }
            return r;
        }
        for (const zip::Entry& e : r->zip_.list()) if (picture(e.name)) r->all_.push_back(e);
        std::sort(r->all_.begin(), r->all_.end(), [](const zip::Entry& a, const zip::Entry& b) { return zip::before(a.name, b.name); });
        r->count = r->all_.size();
        // o tamanho é o da primeira que se consegue abrir
        for (size_t i = 0; i < std::min<size_t>(r->count, 3) && r->w < 1; ++i) {
            Loaded l;
            if (r->load(i, &l)) { r->w = l.w; r->h = l.h; }
        }
        return r->w > 0 ? r : nullptr;
    }
    bool load(size_t i, Loaded* out) override { return i < all_.size() && zip_.read(all_[i], &out->file) && out->open(); }

private:
    static bool picture(const std::string& name) {
        const size_t slash = name.rfind('/'), dot = name.rfind('.');
        const std::string own = slash == std::string::npos ? name : name.substr(slash + 1);
        if (own.empty() || own[0] == '.' || name.compare(0, 8, "__MACOSX") == 0 || dot == std::string::npos) return false;  // o lixo que o Mac junta
        std::string ext = name.substr(dot + 1);
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (const char* k : {"png", "jpg", "jpeg", "webp", "heic", "heif", "bmp"}) if (ext == k) return true;
        return false;
    }
    std::string path_;
    zip::Archive zip_;
    std::vector<zip::Entry> all_;
};

/** Um som que outra app mandou. O ficheiro é uma cópia nossa: apaga-se no fim. */
class Tune : public Reel {
public:
    static constexpr int64_t kMost = int64_t{150} << 20;
    Tune(std::string path, std::string called) : path_(std::move(path)) { name = std::move(called); }
    ~Tune() override { std::remove(path_.c_str()); }
    bool tune() const override { return true; }
    bool load(size_t, Loaded*) override { return false; }
    bool sound(std::vector<uint8_t>* file, int64_t* late) override {
        *late = 0;
        std::FILE* f = std::fopen(path_.c_str(), "rb");
        if (!f) return false;
        std::fseek(f, 0, SEEK_END);
        const long n = std::ftell(f);
        std::rewind(f);
        const bool ok = n > 0 && n <= kMost && (file->resize(static_cast<size_t>(n)), std::fread(file->data(), 1, file->size(), f) == file->size());
        std::fclose(f);
        return ok;
    }

private:
    std::string path_;
};

/** Abre um [Reel] noutro fio: um vídeo comprido leva tempo a percorrer. */
class Finder {
public:
    using Open = std::function<std::shared_ptr<Reel>()>;
    void start(Open open) { job_ = std::async(std::launch::async, std::move(open)); }
    bool busy() const { return job_.valid(); }
    /** Acabou? [out] fica nulo se não se conseguiu abrir. */
    bool take(std::shared_ptr<Reel>* out) {
        if (!job_.valid() || job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
        *out = job_.get();
        return true;
    }

private:
    std::future<std::shared_ptr<Reel>> job_;
};

}  // namespace studio::media
