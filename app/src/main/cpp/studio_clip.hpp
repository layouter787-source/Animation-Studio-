// Os vídeos do modo Studio. O ficheiro fica inteiro ao lado do projeto (video-<n>.mp4) e nunca se mexe nele: um fio descodifica-o à medida que
// a agulha anda, sempre umas imagens à frente. Quem abre o ficheiro é o telemóvel (studio_video.hpp) ou, nos testes, um vídeo a fingir.
#pragma once
#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "studio_yuv.hpp"

namespace studio::clip {

// ---------- os ficheiros ----------
inline std::string nameOf(int64_t n) { return "video-" + std::to_string(n) + ".mp4"; }
/** O número de um ficheiro destes; -1 = não é um. */
inline int64_t numberOf(const std::string& name) {
    if (name.size() < 11 || name.size() > 28 || name.compare(0, 6, "video-") != 0 || name.compare(name.size() - 4, 4, ".mp4") != 0) return -1;
    const std::string n = name.substr(6, name.size() - 10);
    return n.find_first_not_of("0123456789") == std::string::npos ? std::strtoll(n.c_str(), nullptr, 10) : -1;
}
inline std::string folderOf(const std::string& project) { return project.substr(0, project.rfind('/') + 1); }

/** Os vídeos que estão numa pasta. */
inline std::vector<std::string> filesIn(const std::string& folder) {
    std::vector<std::string> out;
    if (DIR* d = ::opendir(folder.c_str())) {
        while (const dirent* e = ::readdir(d)) if (numberOf(e->d_name) >= 0) out.push_back(e->d_name);
        ::closedir(d);
    }
    std::sort(out.begin(), out.end());
    return out;
}
/** Apaga os que o filme já não usa. */
inline void tidy(const std::string& folder, const std::set<int64_t>& used) { for (const std::string& n : filesIn(folder)) if (!used.count(numberOf(n))) std::remove((folder + n).c_str()); }

/** O mesmo vídeo já cá está? O número do que é igual a [n], byte por byte; -1 = não há. */
inline int64_t twin(const std::string& folder, int64_t n) {
    struct File { std::FILE* f; ~File() { if (f) std::fclose(f); } };
    struct stat mine{}, st{};
    if (::stat((folder + nameOf(n)).c_str(), &mine) != 0) return -1;
    for (const std::string& o : filesIn(folder)) {
        if (numberOf(o) == n || ::stat((folder + o).c_str(), &st) != 0 || st.st_size != mine.st_size) continue;
        const File a{std::fopen((folder + nameOf(n)).c_str(), "rb")}, b{std::fopen((folder + o).c_str(), "rb")};
        std::vector<char> x(1u << 18), y(1u << 18);
        bool same = a.f && b.f;
        for (int64_t left = mine.st_size; same && left > 0;) {
            const size_t k = static_cast<size_t>(std::min<int64_t>(left, static_cast<int64_t>(x.size())));
            same = std::fread(x.data(), 1, k, a.f) == k && std::fread(y.data(), 1, k, b.f) == k && std::memcmp(x.data(), y.data(), k) == 0;
            left -= static_cast<int64_t>(k);
        }
        if (same) return numberOf(o);
    }
    return -1;
}

// ---------- uma imagem ----------
/** Tal como sai do descodificador: a luz inteira e a cor (dois a dois) com metade do tamanho. [turn]: quanto se roda para ficar direita. */
struct Shot {
    size_t index = 0;
    int w = 0, h = 0, turn = 0, bt = 709;
    bool full = false;
    std::vector<uint8_t> y, c;
    int cw() const { return (w + 1) / 2; }
    int ch() const { return (h + 1) / 2; }
    bool side() const { return turn == 90 || turn == 270; }
};
/** Copia o que o descodificador emprestou, [k] vezes mais pequeno. */
inline void gather(const yuv::Picture& p, int turn, int k, Shot* s) {
    s->w = std::max(1, p.w / k); s->h = std::max(1, p.h / k);
    s->turn = turn; s->bt = p.bt; s->full = p.full;
    s->y.resize(static_cast<size_t>(s->w) * static_cast<size_t>(s->h));
    s->c.resize(static_cast<size_t>(s->cw()) * static_cast<size_t>(s->ch()) * 2);
    const auto at = [](const yuv::Plane& q, int x, int y) { return q.at + static_cast<std::ptrdiff_t>(y) * q.row + static_cast<std::ptrdiff_t>(x) * q.pixel; };
    for (int y = 0; y < s->h; ++y) {
        uint8_t* o = &s->y[static_cast<size_t>(y) * static_cast<size_t>(s->w)];
        const uint8_t* a = at(p.y, p.x0, p.y0 + y * k);
        if (k == 1 && p.y.pixel == 1) { std::copy(a, a + s->w, o); continue; }
        const uint8_t* b = k > 1 ? a + p.y.row : a;
        const std::ptrdiff_t d = static_cast<std::ptrdiff_t>(p.y.pixel) * k, one = k > 1 ? p.y.pixel : 0;
        for (int x = 0; x < s->w; ++x, a += d, b += d) o[x] = static_cast<uint8_t>((a[0] + a[one] + b[0] + b[one] + 2) >> 2);
    }
    const int lastX = (p.x0 + p.w - 1) >> 1, lastY = (p.y0 + p.h - 1) >> 1;
    for (int y = 0; y < s->ch(); ++y) {
        uint8_t* o = &s->c[static_cast<size_t>(y) * static_cast<size_t>(s->cw()) * 2];
        const int sy = std::min(lastY, (p.y0 >> 1) + y * k);
        for (int x = 0; x < s->cw(); ++x, o += 2) {
            const int sx = std::min(lastX, (p.x0 >> 1) + x * k);
            o[0] = *at(p.u, sx, sy); o[1] = *at(p.v, sx, sy);
        }
    }
}
/** De um ponto da imagem direita (0 a 1) para a imagem tal como está guardada: c = m * (x, y) + o. */
struct Turned { float m[4], o[2]; };  // m por colunas
inline Turned turned(int turn) {
    if (turn == 90) return {{0, -1, 1, 0}, {0, 1}};
    if (turn == 180) return {{-1, 0, 0, -1}, {1, 1}};
    if (turn == 270) return {{0, 1, -1, 0}, {1, 0}};
    return {{1, 0, 0, 1}, {0, 0}};
}
/** A cor num ponto da imagem direita (0 a 1), em 0 a 255. [soft]: o tamanho do que se quer, em píxeis dela (para a encolher sem picar). */
inline void colour(const Shot& s, const yuv::Weights& k, float x, float y, float soft, float rgb[3]) {
    const Turned t = turned(s.turn);
    const float u = (t.m[0] * x + t.m[2] * y + t.o[0]) * static_cast<float>(s.w), v = (t.m[1] * x + t.m[3] * y + t.o[1]) * static_cast<float>(s.h);
    const auto tap = [](const uint8_t* p, int w, int h, int n, float px, float py) {
        px = std::max(0.f, std::min(static_cast<float>(w - 1), px - 0.5f)); py = std::max(0.f, std::min(static_cast<float>(h - 1), py - 0.5f));
        const int a = static_cast<int>(px), b = static_cast<int>(py), a1 = std::min(w - 1, a + 1), b1 = std::min(h - 1, b + 1);
        const float fx = px - static_cast<float>(a), fy = py - static_cast<float>(b);
        const auto g = [&](int i, int j) { return static_cast<float>(p[(static_cast<size_t>(j) * static_cast<size_t>(w) + static_cast<size_t>(i)) * static_cast<size_t>(n)]); };
        return (g(a, b) * (1 - fx) + g(a1, b) * fx) * (1 - fy) + (g(a, b1) * (1 - fx) + g(a1, b1) * fx) * fy;
    };
    const float d = soft > 1.f ? soft * 0.25f : 0.f;
    float l = 0;
    if (d > 0) { for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) l += 0.25f * tap(s.y.data(), s.w, s.h, 1, u + static_cast<float>(i) * d, v + static_cast<float>(j) * d); }
    else l = tap(s.y.data(), s.w, s.h, 1, u, v);
    const float cx = u * 0.5f, cy = v * 0.5f;
    const float U = tap(s.c.data(), s.cw(), s.ch(), 2, cx, cy) - 128.f, V = tap(s.c.data() + 1, s.cw(), s.ch(), 2, cx, cy) - 128.f, Y = (l - static_cast<float>(k.black)) * static_cast<float>(k.y);
    const float out[3] = {Y + static_cast<float>(k.rv) * V, Y - static_cast<float>(k.gu) * U - static_cast<float>(k.gv) * V, Y + static_cast<float>(k.bu) * U};
    for (int i = 0; i < 3; ++i) rgb[i] = std::max(0.f, std::min(255.f, out[i]));
}
/** Uma amostra direita, em RGBA. */
inline std::vector<uint8_t> small(const Shot& s, int w, int h) {
    std::vector<uint8_t> px(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 255);
    const yuv::Weights k = yuv::weights(s.bt, s.full);
    const float soft = static_cast<float>(s.side() ? s.w : s.h) / static_cast<float>(h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float c[3];
        colour(s, k, (static_cast<float>(x) + 0.5f) / static_cast<float>(w), (static_cast<float>(y) + 0.5f) / static_cast<float>(h), soft, c);
        for (size_t i = 0; i < 3; ++i) px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4 + i] = static_cast<uint8_t>(c[i] + 0.5f);
    }
    return px;
}
/** Onde fica o vídeo ([w] x [h]) no quadro do filme: inteiro, ao centro. */
struct Spot { float x = 0, y = 0, w = 0, h = 0; };
inline Spot spotIn(int w, int h, float fw, float fh) {
    const float k = std::min(fw / static_cast<float>(std::max(1, w)), fh / static_cast<float>(std::max(1, h)));
    Spot s;
    s.w = static_cast<float>(w) * k; s.h = static_cast<float>(h) * k;
    s.x = (fw - s.w) * 0.5f; s.y = (fh - s.h) * 0.5f;
    return s;
}

// ---------- quem lê ----------
/** Um vídeo aberto. Só o usa um fio de cada vez. */
class Source {
public:
    virtual ~Source() = default;
    /** O instante de cada imagem (us), por ordem. */
    virtual const std::vector<int64_t>& frames() const = 0;
    /** O tamanho, já direito. */
    virtual std::pair<int, int> size() const = 0;
    /** A imagem de onde é preciso começar para chegar à [i]. */
    virtual size_t sync(size_t i) const = 0;
    /** Lê a imagem [i]: anda para a frente a partir da última, ou salta quando compensa. */
    virtual bool shot(size_t i, Shot* out) = 0;
    /** O som, num ficheiro só dele; [late]: quantos us começa depois da primeira imagem. false = não tem, ou não se conseguiu tirar ([late] = sound::kUnread). */
    virtual bool lift(std::vector<uint8_t>* file, int64_t* late) { (void)file; (void)late; return false; }
};
using Opener = std::function<std::shared_ptr<Source>(const std::string& path)>;
/** Quem os abre. Põe-se ao arrancar; é chamado de vários fios. */
inline Opener& opener() { static Opener o; return o; }

/** Que imagem está no instante [us] a contar da primeira. A folga é para o arredondamento: os 30 por segundo não são inteiros. */
inline size_t indexAt(const std::vector<int64_t>& t, int64_t us) {
    const auto it = std::upper_bound(t.begin(), t.end(), us + t.front() + 4000);
    return it == t.begin() ? 0 : static_cast<size_t>(it - t.begin()) - 1;
}
/** É preciso saltar para ir de [last] (-1 = ainda nada) até [want]? Por poucas imagens não: recomeçar custa mais do que lê-las. */
inline bool jumps(int64_t last, size_t want, size_t sync) { return static_cast<int64_t>(want) <= last || static_cast<int64_t>(sync) > last + 8; }
/** A imagem que se lê a seguir para chegar a [want]. Vai-se aos bocados: vê-se logo algo perto e pode mudar-se de ideias a meio. */
inline size_t stepTo(int64_t last, size_t want, size_t sync) {
    constexpr size_t kStride = 10;
    if (jumps(last, want, sync)) return want - sync > kStride ? sync : want;
    return std::min(want, static_cast<size_t>(last) + kStride);
}

/** Um vídeo a andar com a agulha: pede-se um instante e o fio trata de o ter. */
class Player {
public:
    Player(std::string path, std::atomic<uint64_t>* news) : news_(news), worker_([this, path = std::move(path)] { work(path); }) {}
    ~Player() { quit(); worker_.join(); }
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;
    void quit() { { std::lock_guard<std::mutex> g(m_); quit_ = true; } wake_.notify_all(); }
    bool ended() const { return ended_; }

    /** Quer-se o instante [us]; [rolling]: e a seguir os que vêm. */
    void want(int64_t us, bool rolling) {
        { std::lock_guard<std::mutex> g(m_); if (asked_ && us == us_ && rolling == rolling_) return; us_ = us; rolling_ = rolling; asked_ = true; }
        wake_.notify_all();
    }
    /** A imagem mais perto do que se pediu; [exact]: é mesmo essa (ou não vai haver melhor). */
    std::shared_ptr<const Shot> shown(bool* exact) const {
        std::lock_guard<std::mutex> g(m_);
        return near(exact);
    }
    /** Espera por ela até [ms]. */
    std::shared_ptr<const Shot> wait(int ms) const {
        std::unique_lock<std::mutex> g(m_);
        bool exact = false;
        std::shared_ptr<const Shot> s;
        wake_.wait_for(g, std::chrono::milliseconds(ms), [&] { s = near(&exact); return exact; });
        return s;
    }
    bool working() const { std::lock_guard<std::mutex> g(m_); return !broken_ && asked_ && (times_.empty() || missing() >= 0); }
    bool broken() const { std::lock_guard<std::mutex> g(m_); return broken_; }

private:
    static constexpr size_t kAhead = 3, kKeep = 5;

    size_t goal() const { return std::min(limit_ - 1, indexAt(times_, us_)); }
    bool has(size_t i) const { return std::any_of(ready_.begin(), ready_.end(), [i](const std::shared_ptr<Shot>& s) { return s->index == i; }); }
    int64_t missing() const {
        if (broken_ || !asked_ || times_.empty()) return -1;
        const size_t g = goal(), end = std::min(limit_ - 1, rolling_ ? g + kAhead : g);
        for (size_t i = g; i <= end; ++i) if (!has(i)) return static_cast<int64_t>(i);
        return -1;
    }
    static size_t gap(size_t a, size_t b) { return a > b ? a - b : b - a; }
    std::shared_ptr<const Shot> near(bool* exact) const {
        *exact = broken_;
        if (times_.empty() || ready_.empty()) return nullptr;
        const size_t g = goal();
        const auto it = std::min_element(ready_.begin(), ready_.end(), [g](const auto& a, const auto& b) { return gap(a->index, g) < gap(b->index, g); });
        *exact = *exact || (*it)->index == g;
        return *it;
    }
    void work(const std::string& path) {
        const std::shared_ptr<Source> from = opener() ? opener()(path) : nullptr;
        std::unique_lock<std::mutex> g(m_);
        if (from) times_ = from->frames();
        limit_ = times_.size();
        broken_ = times_.empty();
        int64_t last = -1;
        int failed = 0;
        for (;;) {
            if (broken_) told(g);
            wake_.wait(g, [&] { return quit_ || missing() >= 0; });
            if (quit_) break;
            const size_t want = static_cast<size_t>(missing()), i = stepTo(last, want, from->sync(want));
            std::shared_ptr<Shot> s = spare_ && spare_.use_count() == 1 ? std::move(spare_) : std::make_shared<Shot>();
            spare_.reset();
            g.unlock();
            const bool ok = from->shot(i, s.get());
            g.lock();
            if (!ok) {  // tenta-se outra vez do princípio; se não der, o vídeo acaba ali
                if (++failed > 1) { limit_ = last >= 0 ? std::min(limit_ - 1, static_cast<size_t>(last) + 1) : std::min(limit_ - 1, i); failed = 0; broken_ = limit_ == 0; }
                last = -1;
                continue;
            }
            failed = 0;
            last = static_cast<int64_t>(i);
            s->index = i;
            ready_.push_back(std::move(s));
            if (ready_.size() > kKeep) {
                const size_t now = goal();
                const auto far = std::max_element(ready_.begin(), ready_.end(), [&](const auto& a, const auto& b) { return cost(a->index, now) < cost(b->index, now); });
                spare_ = std::move(*far);
                ready_.erase(far);
            }
            told(g);
        }
        g.unlock();
        ended_ = true;
    }
    /** Do que já passou precisa-se menos do que do que aí vem. */
    size_t cost(size_t i, size_t now) const { return i >= now ? (rolling_ && i - now <= kAhead ? 0 : i - now) : (now - i) * (rolling_ ? 1000 : 1); }
    void told(std::unique_lock<std::mutex>& g) {
        ++*news_;
        g.unlock();
        wake_.notify_all();
        g.lock();
    }

    std::atomic<uint64_t>* news_;
    mutable std::mutex m_;
    mutable std::condition_variable wake_;
    std::vector<int64_t> times_;
    std::vector<std::shared_ptr<Shot>> ready_;
    std::shared_ptr<Shot> spare_;
    int64_t us_ = 0;
    size_t limit_ = 0;
    bool asked_ = false, rolling_ = false, quit_ = false, broken_ = false;
    std::atomic<bool> ended_{false};
    std::thread worker_;
};

/** Os vídeos que estão a ser precisos. Cada pedaço tem o seu; os que já não fazem falta fecham-se, que um telemóvel só aguenta alguns. */
class Booth {
public:
    ~Booth() { clear(); for (auto& p : leaving_) p.reset(); }
    /** Onde estão os ficheiros do projeto aberto. */
    std::string folder;
    /** O filme está a correr. */
    bool rolling = false;

    /** A imagem para [us] do ficheiro [file], no pedaço [piece]: a que houver agora, ou nula. [late] fica true se ainda não é a certa. */
    std::shared_ptr<const Shot> look(int64_t piece, int64_t file, int64_t us, bool* late) {
        Player& p = of(piece, file);
        p.want(us, rolling);
        bool exact = false;
        std::shared_ptr<const Shot> s = p.shown(&exact);
        *late = *late || !exact;
        return s;
    }
    /** A imagem certa, mesmo que seja preciso esperar por ela. */
    std::shared_ptr<const Shot> exact(int64_t piece, int64_t file, int64_t us) {
        Player& p = of(piece, file);
        p.want(us, true);
        return p.wait(6000);
    }
    /** Vai ser preciso daqui a pouco: abre-se já, parado na primeira imagem. */
    void ready(int64_t piece, int64_t file, int64_t us) { of(piece, file).want(us, false); }
    /** Começa outra imagem do filme: o que não se pediu desde a anterior pode fechar-se, se já forem muitos. */
    void turn() {
        ++round_;
        while (open_.size() > kMost) {
            const auto old = std::min_element(open_.begin(), open_.end(), [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
            if (old->second.used + 2 > round_) break;
            leave(old);
        }
        sweep();
    }
    void clear() { while (!open_.empty()) leave(open_.begin()); sweep(); }
    uint64_t news() const { return news_; }
    bool working() const { return std::any_of(open_.begin(), open_.end(), [](const auto& p) { return p.second.player->working(); }); }
    size_t open() const { return open_.size(); }

private:
    static constexpr size_t kMost = 3;
    using Key = std::pair<int64_t, int64_t>;
    struct Open { std::unique_ptr<Player> player; uint64_t used = 0; };
    Player& of(int64_t piece, int64_t file) {
        Open& o = open_[{piece, file}];
        if (!o.player) o.player = std::make_unique<Player>(folder + nameOf(file), &news_);
        o.used = round_;
        return *o.player;
    }
    /** Fecha-se sem esperar: o fio dele acaba sozinho e só depois se arruma. */
    void leave(std::map<Key, Open>::iterator at) { at->second.player->quit(); leaving_.push_back(std::move(at->second.player)); open_.erase(at); }
    void sweep() { leaving_.erase(std::remove_if(leaving_.begin(), leaving_.end(), [](const auto& p) { return p->ended(); }), leaving_.end()); }

    std::atomic<uint64_t> news_{0};
    std::map<Key, Open> open_;
    std::vector<std::unique_ptr<Player>> leaving_;
    uint64_t round_ = 0;
};
/** Os do ecrã e, à parte para não se atrapalharem, os de quem exporta. Só no fio principal. */
inline Booth& booth(bool film = false) { static Booth screen, out; return film ? out : screen; }

// ---------- as miniaturas da fita ----------
/** Uma por segundo (até 60 por vídeo), só com imagens que se abrem de um salto. */
class Stills {
public:
    static constexpr int kTall = 72;
    struct Strip { int w = 0, h = 0; int64_t length = 0; std::vector<std::vector<uint8_t>> px; };
    ~Stills() { clear(); }

    /** A miniatura para o instante [us]; nula enquanto não há nenhuma perto. */
    const std::vector<uint8_t>* at(const std::string& path, int64_t us, int* w, int* h) {
        std::lock_guard<std::mutex> g(m_);
        const auto had = all_.find(path);
        if (had == all_.end()) {
            all_[path];
            line_.push_back(path);
            if (!worker_.joinable()) worker_ = std::thread([this] { work(); });
            wake_.notify_all();
            return nullptr;
        }
        const Strip& s = had->second;
        if (s.px.empty() || s.length <= 0) return nullptr;
        const int64_t n = static_cast<int64_t>(s.px.size());
        for (int64_t k = std::max<int64_t>(0, std::min(n - 1, us * n / s.length)); k >= 0; --k) if (!s.px[static_cast<size_t>(k)].empty()) { *w = s.w; *h = s.h; return &s.px[static_cast<size_t>(k)]; }
        return nullptr;
    }
    /** Uma só imagem, a do instante [us], com [tall] de altura: para se ver bem de perto num painel. Enquanto não chega, nula. Vale o último pedido. */
    const std::vector<uint8_t>* close(const std::string& path, int64_t us, int tall, int* w, int* h) {
        std::lock_guard<std::mutex> g(m_);
        for (const Near& n : near_) if (n.path == path && n.us == us && n.tall == tall) { *w = n.w; *h = n.h; return n.px.empty() ? nullptr : &n.px; }
        for (Near& n : asks_) if (n.path == path) { n.us = us; n.tall = tall; return nullptr; }
        asks_.push_back({path, us, tall, 0, 0, {}});
        if (!worker_.joinable()) worker_ = std::thread([this] { work(); });
        wake_.notify_all();
        return nullptr;
    }
    uint64_t news() const { return news_; }
    bool working() const { std::lock_guard<std::mutex> g(m_); return busy_ || !line_.empty() || !asks_.empty(); }
    /** O projeto fechou. */
    void clear() {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; line_.clear(); asks_.clear(); }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();
        all_.clear(); near_.clear();
        quit_ = busy_ = false;
    }

private:
    struct Near { std::string path; int64_t us = 0; int tall = 0, w = 0, h = 0; std::vector<uint8_t> px; };
    /** As imagens de perto que se pediram. O vídeo fica aberto enquanto se continuar a pedir do mesmo. */
    void nearer(std::unique_lock<std::mutex>& g) {
        std::string path;
        std::shared_ptr<Source> from;
        while (!quit_ && !asks_.empty()) {
            Near n = asks_.front();
            asks_.erase(asks_.begin());
            g.unlock();
            if (!from || path != n.path) { from.reset(); from = opener() ? opener()(n.path) : nullptr; path = n.path; }
            Shot shot;
            if (from && !from->frames().empty() && from->shot(indexAt(from->frames(), n.us), &shot)) {
                n.h = n.tall;
                n.w = std::max(1, std::min(n.tall * 4, n.tall * from->size().first / std::max(1, from->size().second)));
                n.px = small(shot, n.w, n.h);
            }
            g.lock();
            near_.push_back(std::move(n));  // se não se conseguiu ler fica vazia, e não se volta a tentar
            if (near_.size() > 6) near_.erase(near_.begin());
            ++news_;
        }
    }
    void work() {
        std::unique_lock<std::mutex> g(m_);
        for (;;) {
            busy_ = false;
            wake_.wait(g, [&] { return quit_ || !line_.empty() || !asks_.empty(); });
            if (quit_) return;
            busy_ = true;
            nearer(g);
            if (quit_) return;
            if (line_.empty()) continue;
            const std::string path = line_.front();
            line_.erase(line_.begin());
            busy_ = true;
            g.unlock();
            const std::shared_ptr<Source> from = opener() ? opener()(path) : nullptr;
            const std::vector<int64_t> none, &t = from ? from->frames() : none;
            const int64_t length = t.empty() ? 0 : t.back() - t.front() + 1;
            const size_t n = static_cast<size_t>(std::max<int64_t>(1, std::min<int64_t>(60, length / 1000000)));
            g.lock();
            if (t.empty()) continue;
            Strip& s = all_[path];
            s.h = kTall;
            s.w = std::max(1, std::min(kTall * 4, kTall * from->size().first / std::max(1, from->size().second)));
            s.length = length;
            s.px.assign(n, {});
            size_t last = t.size();
            for (size_t k = 0; k < n && !quit_; ++k) {
                const size_t i = from->sync(indexAt(t, static_cast<int64_t>(k) * length / static_cast<int64_t>(n)));
                if (i == last) continue;  // a de trás ainda serve
                last = i;
                const int w = s.w, h = s.h;
                g.unlock();
                Shot shot;
                std::vector<uint8_t> px;
                if (from->shot(i, &shot)) px = small(shot, w, h);
                g.lock();
                if (!quit_) s.px[k] = std::move(px);
                ++news_;
                nearer(g);  // quem está a olhar passa à frente da fita
            }
        }
    }
    mutable std::mutex m_;
    std::condition_variable wake_;
    std::map<std::string, Strip> all_;
    std::vector<std::string> line_;
    std::vector<Near> near_, asks_;
    std::atomic<uint64_t> news_{0};
    bool quit_ = false, busy_ = false;
    std::thread worker_;
};
inline Stills& stills() { static Stills s; return s; }

/** Um vídeo a chegar ao projeto: enche-se noutro fio. */
struct Came {
    int64_t file = -1;
    std::string name;
    std::atomic<int> part{0};  // quanto já se copiou, em milésimos
    std::atomic<bool> ok{false};
    int w = 0, h = 0, fps = 30;
    int64_t us = 0;            // quanto dura
};

}  // namespace studio::clip
