// Os cenários 3D no filme: abri-los (seja qual for o formato), tê-los prontos num fio à parte, e o que a câmara do filme vê deles. É a mesma câmara
// das folhas desenhadas: uma folha no plano dela e o ponto do cenário para onde ela olha andam, crescem e rodam juntos.
#pragma once
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

#include "studio_gltf.hpp"
#include "studio_mesh3d.hpp"
#include "studio_motion.hpp"
#include "studio_photo.hpp"
#include "studio_prisma.hpp"
#include "studio_light.hpp"
#include "studio_world.hpp"
#include "studio_xform.hpp"
#include "studio_zip.hpp"

namespace studio::scenery {

using world::Mat;
using world::Vec;

constexpr size_t kMost = size_t{120} << 20;  // o maior ficheiro que se aceita

/** Um cenário pronto a pintar, com as imagens já abertas. */
struct Ready {
    world::World world;
    std::vector<std::shared_ptr<const png::Image>> images;  // a par de world.pictures; as que não se abriram faltam. Partilham-se: a mesma textura noutra cena não se copia
    struct Lamp { int node; Vec at; float size; float ink[3]; };
    std::vector<Lamp> lamps;         // o que tem luz própria, para iluminar o resto
    Vec middle;                      // onde está o que se vê, no primeiro instante, e até onde chega
    float reach = 1.f;
    int lens = -1;                   // a câmara que veio com ele
    static constexpr int kFaceW = 256, kFaceH = 144;
    std::vector<uint8_t> face;       // uma amostra pequena, sobre branco, para a fita
    float length = 0.f;              // quanto duram as animações, em segundos (0 = está parado)
};
/** Procura o que tem luz própria. Todas ficam na lista: as mais fortes escolhem-se em cada instante, que o que se anima cresce e apaga-se. */
inline void ignite(Ready& r) {
    r.lamps.clear();
    if (!r.world.lamps) return;
    for (size_t i = 0; i < r.world.nodes.size(); ++i) if (r.world.nodes[i].mesh >= 0) for (const world::Part& p : r.world.meshes[static_cast<size_t>(r.world.nodes[i].mesh)]->parts) {
        if (p.material < 0 || p.at.empty()) continue;
        const world::Material& m = r.world.materials[static_cast<size_t>(p.material)];
        if (std::max({m.glow[0], m.glow[1], m.glow[2]}) < 0.02f) continue;
        Vec low = p.at[0], high = low;
        for (const Vec& v : p.at) { low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)}; high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)}; }
        float area = 0.f;  // conta a pele que dá luz, e não a caixa: um aro fino e largo dá pouca
        for (size_t t = 0; t + 2 < p.index.size(); t += 3) { const Vec o = p.at[p.index[t]], n = world::cross(p.at[p.index[t + 1]] - o, p.at[p.index[t + 2]] - o); area += std::sqrt(world::dot(n, n)) * 0.5f; }
        r.lamps.push_back({static_cast<int>(i), (low + high) * 0.5f, std::sqrt(area / 12.566371f), {m.glow[0], m.glow[1], m.glow[2]}});
    }
    const auto power = [&](const Ready::Lamp& l) { const Vec s = r.world.nodes[static_cast<size_t>(l.node)].place.size; return l.size * l.size * std::max({l.ink[0], l.ink[1], l.ink[2]}) * std::fabs(s.x * s.y * s.z); };
    std::stable_sort(r.lamps.begin(), r.lamps.end(), [&](const auto& a, const auto& b) { return power(a) > power(b); });
}
/** Onde estão e quanto dão, com cada coisa no seu lugar [pose]. */
inline int lit(const Ready& r, const std::vector<Mat>& pose, light::Lamp out[light::kLamps]) {
    int n = 0;
    float power[light::kLamps];
    for (const Ready::Lamp& l : r.lamps) {
        const Mat& m = pose[static_cast<size_t>(l.node)];
        const float big = std::cbrt(std::fabs(world::dot(world::cross({m.m[0], m.m[1], m.m[2]}, {m.m[4], m.m[5], m.m[6]}), {m.m[8], m.m[9], m.m[10]}))), s = l.size * big;
        if (!(s > 0.f) || !std::isfinite(s)) continue;
        const float strong = s * s * std::max({l.ink[0], l.ink[1], l.ink[2]});
        int at = n;
        while (at > 0 && power[at - 1] < strong) --at;
        if (at == light::kLamps) continue;
        n = std::min(n + 1, light::kLamps);
        for (int k = n - 1; k > at; --k) { out[k] = out[k - 1]; power[k] = power[k - 1]; }
        power[at] = strong;
        out[at].at = m.point(l.at); out[at].wide = s * s;
        for (int k = 0; k < 3; ++k) out[at].ink[k] = l.ink[k] * s * s * light::kGlowing;
    }
    return n;
}
struct Shot;
struct Pin;
struct View;
inline std::vector<uint8_t> paint(const Ready& r, const Shot& shot, int width, int height, const std::vector<Pin>& pins = {}, const View* own = nullptr);
inline void portrait(Ready& r);
struct Opened { std::shared_ptr<const Ready> ready; world::Trouble trouble = world::Trouble::None; };

inline std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32); return s; }
inline bool ends(const std::string& s, const char* with) { const size_t n = std::strlen(with); return s.size() >= n && s.compare(s.size() - n, n, with) == 0; }

/** Só as formas. Um ZIP pode trazer o cenário e os ficheiros que ele usa. */
inline world::Loaded parse(const uint8_t* d, size_t n, const gltf::Beside& beside = {}) {
    using world::Trouble;
    if (n < 16) return {nullptr, Trouble::Broken};
    if (!std::memcmp(d, "glTF", 4)) return gltf::read(d, n, beside);
    if (d[1] == 'K' && d[2] == 3 && d[3] == 4 && !beside) {  // um ZIP; no do Prisma o primeiro byte vem trocado
        zip::Archive z;
        if (!z.open(d, n)) return {nullptr, Trouble::Broken};
        for (const zip::Entry& e : z.list()) if (ends(e.name, ".proj")) return prisma::read(z);
        for (const char* kind : {".glb", ".gltf", ".obj", ".prisma", ".stl"}) for (const zip::Entry& e : z.list()) {
            if (!ends(lower(e.name), kind) || e.name.compare(0, 8, "__MACOSX") == 0) continue;
            std::vector<uint8_t> file;
            if (!z.read(e, &file)) return {nullptr, Trouble::Broken};
            if (!std::strcmp(kind, ".prisma")) return parse(file.data(), file.size());
            const std::string folder = e.name.substr(0, e.name.rfind('/') + 1);
            return parse(file.data(), file.size(), [&](const std::string& name, std::vector<uint8_t>* out) {
                std::string want = name;
                while (want.compare(0, 2, "./") == 0) want.erase(0, 2);
                for (const zip::Entry& q : z.list()) if (q.name == folder + want) return z.read(q, out);
                const std::string leaf = lower("/" + want.substr(want.rfind('/') + 1));  // noutra pasta, ou com outras maiúsculas
                for (const zip::Entry& q : z.list()) if (ends(lower("/" + q.name), leaf.c_str())) return z.read(q, out);
                return false;
            });
        }
        return {nullptr, Trouble::Empty};
    }
    size_t i = d[0] == 0xEF ? 3 : 0;
    while (i < n && (d[i] == ' ' || d[i] == '\n' || d[i] == '\r' || d[i] == '\t')) ++i;
    if (i < n && d[i] == '{') return gltf::read(d, n, beside);
    if (world::isBinaryStl(d, n) || (!std::memcmp(d, "solid", 5) && std::string(reinterpret_cast<const char*>(d), std::min<size_t>(n, 1000)).find("facet") != std::string::npos)) return world::readStl(d, n);
    if (std::memchr(d, 0, std::min<size_t>(n, 4096))) return {nullptr, Trouble::Broken};  // não é texto
    return world::readObj(d, n, beside);
}

inline Opened open(const std::vector<uint8_t>& file) {
    world::Loaded got = parse(file.data(), file.size());
    if (!got.world) return {nullptr, got.trouble};
    auto r = std::make_shared<Ready>();
    r->world = *got.world;
    got.world.reset();
    world::World& w = r->world;
    const int side = w.pictures.size() <= 6 ? 2048 : w.pictures.size() <= 24 ? 1024 : 512;  // todas juntas têm de caber num telemóvel
    r->images.resize(w.pictures.size());
    for (size_t i = 0; i < w.pictures.size(); ++i) {
        std::vector<uint8_t> f = std::move(w.pictures[i].file);
        png::Image img;
        if (f.empty() || !photo::open(f.data(), f.size(), &img)) continue;
        r->images[i] = std::make_shared<const png::Image>(std::max(img.w, img.h) > side ? photo::reduced(img, side) : std::move(img));
    }
    const std::vector<Mat> pose = w.pose(0);
    const world::World::Box b = w.box(pose);
    r->middle = (b.low + b.high) * 0.5f;
    const Vec half = b.high - r->middle;
    r->reach = std::max(1e-4f, std::sqrt(world::dot(half, half)));
    if (!std::isfinite(r->reach) || !std::isfinite(r->middle.x + r->middle.y + r->middle.z)) return {nullptr, world::Trouble::Broken};
    for (size_t i = 0; i < w.nodes.size() && r->lens < 0; ++i) if (w.nodes[i].lens >= 0) r->lens = static_cast<int>(i);
    r->length = w.length();
    ignite(*r);
    portrait(*r);
    return {std::move(r), world::Trouble::None};
}

/** O que se diz de um ficheiro que não dá. */
inline const char* why(world::Trouble t) {
    switch (t) {
        case world::Trouble::Packed: return "Este cenário está comprimido. Exporta-o sem compressão";
        case world::Trouble::Missing: return "Faltam ficheiros do cenário. Junta-os todos num ZIP, ou usa GLB";
        case world::Trouble::Empty: return "Este ficheiro não tem nada para ver em 3D";
        case world::Trouble::Huge: return "Este cenário é demasiado pesado para o telemóvel";
        default: return "Não se conseguiu ler este cenário";
    }
}

// ---------- o que se vê ----------
/** O que se quer ver: o instante, quanto se rodou à volta dele, e o que a câmara do filme faz a uma folha que está no plano dela. */
struct Shot {
    float time = 0.f, turn = 0.f, tilt = 0.f;
    Xform place;             // no filme, que tem [fw] x [fh]
    Xform frame;             // do filme para a imagem
    float fw = 1.f, fh = 1.f;
    motion::Walk walk;       // e quanto se andou por dentro dele
    bool operator==(const Shot& o) const { return time == o.time && turn == o.turn && tilt == o.tilt && place == o.place && frame == o.frame && fw == o.fw && fh == o.fh && walk == o.walk; }
};
struct View {
    std::vector<Mat> pose;   // onde está cada coisa do cenário
    Mat back;                // do cenário para diante da câmara (ela olha para -Z)
    Vec eye;
    float yfov = 0.8f, plane = 1.f;  // [plane]: a que distância está o plano da câmara
    bool mirrored = false;   // as faces dão a volta ao contrário
};
/** Uma folha dentro do cenário (studio_seat.hpp): os cantos da imagem dela (em cima à esquerda, à direita, em baixo à esquerda, à direita). */
struct Pin {
    size_t part = 0, host = 0;   // que pedaço do filme é, e o do cenário
    Vec at[4];
    float deep = 1.f, opacity = 1.f;
    uint32_t tex = 0;            // a imagem: na GPU
    const uint8_t* px = nullptr; // ou aqui, [w] x [h], já multiplicada pela transparência
    int w = 0, h = 0;
};
/** Uma peça que está a ser mexida agora (esculpir): vai inteira para a GPU a cada imagem, no lugar da peça [node], que no cenário fica sem pontos. */
struct Live {
    struct Dot { float at[3]; uint32_t normal; uint8_t tint = 255, more[3] = {0, 0, 0}; };  // a normal em 10 bits por eixo; [tint]: quanto se escurece
    struct Run { int material; size_t first, count; };
    std::vector<Dot> dots;
    std::vector<uint32_t> index;
    std::vector<Run> runs;           // uma por material
    uint64_t form = 0, stir = 0;     // muda quando mudam os triângulos; quando muda algum ponto
};
inline Mat move(Vec v) { Mat m; m.m[12] = v.x; m.m[13] = v.y; m.m[14] = v.z; return m; }
inline Mat spin(Vec axis, float a) { world::Place p; const float s = std::sin(a * 0.5f); p.turn = {axis.x * s, axis.y * s, axis.z * s, std::cos(a * 0.5f)}; return p.matrix(); }

inline View view(const Ready& r, const Shot& s) {
    View v;
    const float t = r.length > 0.f ? std::fmod(std::max(0.f, s.time), r.length) : 0.f;  // acaba e volta ao princípio
    v.pose = r.world.pose(t);
    Mat eye;
    if (r.lens >= 0) {
        world::Place p = world::placeOf(v.pose[static_cast<size_t>(r.lens)]);
        p.size = {1, 1, 1};
        eye = p.matrix();
        v.yfov = std::max(0.05f, std::min(2.8f, r.world.lenses[static_cast<size_t>(r.world.nodes[static_cast<size_t>(r.lens)].lens)].yfov));
    } else {  // não trouxe câmara: um pouco de cima e de lado, com tudo à vista
        const float narrow = std::min(v.yfov, 2.f * std::atan(std::tan(v.yfov * 0.5f) * s.fw / s.fh));
        eye = move(r.middle) * spin({0, 1, 0}, 0.6f) * spin({1, 0, 0}, -0.42f) * move({0, 0, r.reach / std::sin(narrow * 0.5f)});
    }
    const Vec at{eye.m[12], eye.m[13], eye.m[14]}, ahead{-eye.m[8], -eye.m[9], -eye.m[10]};
    const float straight = world::dot(r.middle - at, ahead), far = straight > r.reach * 0.05f ? straight : std::max(r.reach * 0.5f, 1e-3f);  // a que distância está o plano dela
    if (s.turn != 0.f || s.tilt != 0.f) {
        const Vec to = at + ahead * far;
        eye = move(to) * spin({0, 1, 0}, s.turn) * move({-to.x, -to.y, -to.z}) * eye * move({0, 0, -far}) * spin({1, 0, 0}, s.tilt) * move({0, 0, far});
    }
    // andar com uma folha no plano da câmara é andar com a câmara: o que fica mais perto anda mais, o que está longe anda menos
    const float unit = s.fh * 0.5f / std::tan(v.yfov * 0.5f) / far;  // píxeis do filme por cada unidade do cenário, no plano dela
    const float cx = s.fw * 0.5f, cy = s.fh * 0.5f, grow = std::max(1e-3f, s.place.scale);
    float x, y;
    s.place.apply(cx, cy, &x, &y);
    Mat flip;
    if (s.place.flip) flip.m[0] = -1.f;
    v.back = move({(x - cx) / (unit * grow), -(y - cy) / (unit * grow), far - far / grow}) * spin({0, 0, 1}, -s.place.angle) * flip * world::inverse(eye);
    if (!s.walk.still()) {  // sai-se do sítio e olha-se à volta daí, com os pés no chão: para os lados é sempre em pé
        const Mat was = world::inverse(v.back);
        const Vec p = was.point({}), to = p + Vec{s.walk.x, s.walk.y, s.walk.z} * r.reach;
        v.back = world::inverse(move(to) * spin({0, 1, 0}, s.walk.yaw) * move({-p.x, -p.y, -p.z}) * was * spin({1, 0, 0}, s.walk.pitch));
    }
    v.eye = world::inverse(v.back).point({});
    v.plane = far / grow;
    v.mirrored = s.place.flip != s.frame.flip;
    return v;
}
/** Quanto se anda num segundo a partir de [v], em tamanhos do cenário: devagar entre as coisas, depressa quando está tudo longe. Conta o que está mais perto (um em cada vinte pontos), para uma serra ao fundo não fazer correr. */
inline float pace(const Ready& r, const View& v) {
    std::vector<float> d;
    for (const world::Node& o : r.world.nodes) if (o.mesh >= 0) for (const world::Part& p : r.world.meshes[static_cast<size_t>(o.mesh)]->parts) for (const Vec q : r.world.points(o, p, v.pose)) d.push_back(world::dot(q - v.eye, q - v.eye));
    if (d.empty()) return 0.45f;
    const auto k = d.begin() + static_cast<std::ptrdiff_t>(d.size() / 20);
    std::nth_element(d.begin(), k, d.end());
    return std::max(0.004f, std::min(0.45f, 0.9f * std::sqrt(*k) / r.reach));
}
/** De diante da câmara para a imagem de [w] x [h]: a primeira linha é a de cima, e a profundidade vai de -1 ([near]) a 1 ([far]). */
inline Mat lens(const View& v, const Shot& s, int w, int h, float near, float far) {
    const float k = s.fh * 0.5f / std::tan(v.yfov * 0.5f);
    float a[4], cx, cy;
    s.frame.linear(a);
    s.frame.apply(s.fw * 0.5f, s.fh * 0.5f, &cx, &cy);
    const float px = 2.f / static_cast<float>(w), py = 2.f / static_cast<float>(h);
    Mat m;
    m.m = {a[0] * k * px, a[1] * k * py, 0, 0, -a[2] * k * px, -a[3] * k * py, 0, 0, 1 - cx * px, 1 - cy * py, -(far + near) / (far - near), -1, 0, 0, -2 * far * near / (far - near), 0};
    return m;
}

// ---------- tê-los prontos ----------
/** Abre-os num fio e guarda os últimos. Chama-se só do fio da interface. */
class Cabinet {
public:
    static constexpr size_t kKept = 4;
    using Key = std::pair<uint64_t, int64_t>;  // o projeto e o ficheiro nele
    using Read = std::function<bool(int64_t, std::vector<uint8_t>*)>;
    ~Cabinet() { { std::lock_guard<std::mutex> g(m_); quit_ = true; } wake_.notify_all(); if (worker_.joinable()) worker_.join(); }
    uint64_t project = 0;
    Read read;  // como se lê um ficheiro do projeto

    /** O cenário [file], se já está pronto; se não, fica pedido e [late] diz que há de chegar. */
    std::shared_ptr<const Ready> look(int64_t file, bool* late) {
        const Key k{project, file};
        std::unique_lock<std::mutex> g(m_);
        if (const auto it = find(k); it != ready_.end()) { if (it != ready_.begin()) std::rotate(ready_.begin(), it, it + 1); return ready_.front().second; }
        if (busy_ != k && !files_.count(k)) {
            g.unlock();
            std::vector<uint8_t> f;
            if (!read || !read(file, &f)) f.clear();
            g.lock();
            files_[k] = std::move(f);
            line_.push_back(k);
            if (!worker_.joinable()) worker_ = std::thread([this] { work(); });
            wake_.notify_all();
        }
        if (late) *late = true;
        return nullptr;
    }
    /** O mesmo, mas espera por ele: para exportar. */
    std::shared_ptr<const Ready> exact(int64_t file) {
        bool late = false;
        if (auto r = look(file, &late); r || !late) return r;
        std::unique_lock<std::mutex> g(m_);
        done_.wait(g, [&] { return find({project, file}) != ready_.end(); });
        return find({project, file})->second;
    }
    /** Acabou de se importar: já está aberto. */
    void put(int64_t file, std::shared_ptr<const Ready> r) { std::lock_guard<std::mutex> g(m_); keep({project, file}, std::move(r)); }
    bool working() const { std::lock_guard<std::mutex> g(m_); return !line_.empty() || busy_.second >= 0; }
    /** Muda quando fica mais algum pronto. */
    uint64_t news() const { std::lock_guard<std::mutex> g(m_); return news_; }
    void clear() { std::lock_guard<std::mutex> g(m_); ready_.clear(); files_.clear(); line_.clear(); }

private:
    using Kept = std::deque<std::pair<Key, std::shared_ptr<const Ready>>>;
    Kept::iterator find(Key k) { return std::find_if(ready_.begin(), ready_.end(), [&](const auto& r) { return r.first == k; }); }
    void keep(Key k, std::shared_ptr<const Ready> r) {
        if (find(k) != ready_.end()) return;
        ready_.emplace_front(k, std::move(r));
        while (ready_.size() > kKept) ready_.pop_back();
        ++news_;
        done_.notify_all();
    }
    void work() {
        std::unique_lock<std::mutex> g(m_);
        for (;;) {
            wake_.wait(g, [&] { return quit_ || !line_.empty(); });
            if (quit_) return;
            busy_ = line_.front();
            line_.pop_front();
            const std::vector<uint8_t> f = std::move(files_[busy_]);
            files_.erase(busy_);
            g.unlock();
            auto r = f.empty() ? nullptr : open(f).ready;  // o que não se consegue abrir fica nulo, e não se volta a tentar
            g.lock();
            keep(busy_, std::move(r));
            busy_ = {0, -1};
        }
    }
    mutable std::mutex m_;
    std::condition_variable wake_, done_;
    std::map<Key, std::vector<uint8_t>> files_;
    std::deque<Key> line_;
    Kept ready_;
    Key busy_{0, -1};
    uint64_t news_ = 0;
    bool quit_ = false;
    std::thread worker_;
};
inline Cabinet& cabinet() { static Cabinet c; return c; }

// ---------- pintar sem GPU ----------
/** Pinta-o na CPU numa imagem RGBA com as cores multiplicadas pela transparência. É para as capas e para quando não há GPU: a imagem é a mesma. */
/** Onde calha um ponto da imagem numa folha: ([u], [v]) de 0 a 1, e 1/w. */
struct Card {
    Bend back;
    Card(const Mat& to, const Vec at[4]) {
        const Vec e[3] = {at[1] - at[0], at[2] - at[0], at[0]};
        Bend b;
        for (int i = 0; i < 3; ++i) for (int r = 0; r < 3; ++r) { const int k = r == 2 ? 3 : r; b.m[3 * r + i] = to.m[static_cast<size_t>(k)] * e[i].x + to.m[static_cast<size_t>(4 + k)] * e[i].y + to.m[static_cast<size_t>(8 + k)] * e[i].z + (i == 2 ? to.m[static_cast<size_t>(12 + k)] : 0.f); }
        back = b.inverse();
    }
    float hit(float x, float y, float* u, float* v) const {
        const float* m = back.m;
        const float t = m[6] * x + m[7] * y + m[8];
        *u = (m[0] * x + m[1] * y + m[2]) / t; *v = (m[3] * x + m[4] * y + m[5]) / t;
        return t > 0.f && *u >= 0.f && *u <= 1.f && *v >= 0.f && *v <= 1.f ? t : 0.f;
    }
};
inline void sampleCard(const Pin& p, float u, float v, float out[4]) {
    const float x = std::max(0.f, std::min(static_cast<float>(p.w) - 1.f, u * static_cast<float>(p.w) - 0.5f)), y = std::max(0.f, std::min(static_cast<float>(p.h) - 1.f, v * static_cast<float>(p.h) - 0.5f));
    const int x0 = static_cast<int>(x), y0 = static_cast<int>(y), x1 = std::min(p.w - 1, x0 + 1), y1 = std::min(p.h - 1, y0 + 1);
    const float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
    const auto at = [&](int a, int b, int k) { return static_cast<float>(p.px[(static_cast<size_t>(b) * static_cast<size_t>(p.w) + static_cast<size_t>(a)) * 4 + static_cast<size_t>(k)]); };
    for (int k = 0; k < 4; ++k) out[k] = ((at(x0, y0, k) * (1 - fx) + at(x1, y0, k) * fx) * (1 - fy) + (at(x0, y1, k) * (1 - fx) + at(x1, y1, k) * fx) * fy) / 255.f;
}
inline std::vector<uint8_t> paint(const Ready& r, const Shot& shot, int width, int height, const std::vector<Pin>& pins, const View* own) {
    constexpr int kFine = 2;  // cada píxel são 2 x 2
    const int W = width * kFine, H = height * kFine;
    const View v = own ? *own : view(r, shot);
    const Mat to = lens(v, shot, width, height, 1.f, 2.f) * v.back;  // a profundidade que conta é 1/w
    std::vector<float> near(static_cast<size_t>(W) * static_cast<size_t>(H), 0.f), ink(near.size() * 4, 0.f);
    struct Corner { float x, y, w; Vec at, normal, raw, face; float uv[2], tint[4]; };
    const auto clipW = [&](Vec p) { return to.m[3] * p.x + to.m[7] * p.y + to.m[11] * p.z + to.m[15]; };
    const float least = r.reach * 1e-3f;
    const light::Mood& mood = light::mood(r.world.mood);
    light::Lamp lamps[light::kLamps];
    const int many = lit(r, v.pose, lamps);
    const auto there = [&](int i) { return i >= 0 && r.images[static_cast<size_t>(i)] && r.images[static_cast<size_t>(i)]->w > 0; };
    const auto shown = [](float x) { x = std::max(0.f, std::min(1.f, x)); return x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1.f / 2.4f) - 0.055f; };
    const auto lit = [](uint8_t c) { static const std::vector<float> t = [] { std::vector<float> q; for (int i = 0; i < 256; ++i) q.push_back(world::light(static_cast<float>(i) / 255.f)); return q; }(); return t[c]; };
    const auto sample = [&](const png::Image& img, const world::Picture& p, float u, float w, float out[4]) {
        const auto value = [&](uint8_t c) { return p.plain ? static_cast<float>(c) / 255.f : lit(c); };
        u = u * static_cast<float>(img.w) - 0.5f; w = w * static_cast<float>(img.h) - 0.5f;
        if (!std::isfinite(u + w) || std::fabs(u) > 1e8f || std::fabs(w) > 1e8f) u = w = 0.f;
        const float fu = std::floor(u), fv = std::floor(w), du = u - fu, dv = w - fv;
        const auto wrap = [](int i, int n, bool repeat) { return repeat ? ((i % n) + n) % n : std::max(0, std::min(n - 1, i)); };
        for (int k = 0; k < 4; ++k) out[k] = 0.f;
        for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
            const uint8_t* q = &img.rgba[(static_cast<size_t>(wrap(static_cast<int>(fv) + j, img.h, p.repeatY)) * static_cast<size_t>(img.w) + static_cast<size_t>(wrap(static_cast<int>(fu) + i, img.w, p.repeatX))) * 4];
            const float k = (i ? du : 1 - du) * (j ? dv : 1 - dv);
            for (int c = 0; c < 3; ++c) out[c] += value(q[c]) * k;
            out[3] += static_cast<float>(q[3]) / 255.f * k;
        }
    };
    // o que o sol vê: a distância a ele do que lhe está mais perto, em cada ponto
    const Mat sun = light::fromSun(mood, r.middle, r.reach);
    constexpr int D = light::kDark;
    std::vector<float> dark(static_cast<size_t>(D) * static_cast<size_t>(D), 1.f);
    for (const world::Node& o : r.world.nodes) if (o.mesh >= 0) for (const world::Part& p : r.world.meshes[static_cast<size_t>(o.mesh)]->parts) {
        static const world::Material none;
        const world::Material& m = p.material >= 0 ? r.world.materials[static_cast<size_t>(p.material)] : none;
        if (m.glass) continue;
        const bool holes = m.cut > 0 && m.picture >= 0 && !p.uv.empty() && there(m.picture);
        std::vector<Vec> at = r.world.points(o, p, v.pose);
        for (Vec& e : at) { e = sun.point(e); e = {(e.x * 0.5f + 0.5f) * D, (e.y * 0.5f + 0.5f) * D, e.z * 0.5f + 0.5f}; }
        for (size_t t = 0; t + 2 < p.index.size(); t += 3) {
            const uint32_t ia = p.index[t], ib = p.index[t + 1], ic = p.index[t + 2];
            const Vec A = at[ia], B = at[ib], C = at[ic];
            const float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
            if (area == 0.f || !std::isfinite(area)) continue;
            const auto clip = [&](float x) { return static_cast<int>(std::max(0.f, std::min(static_cast<float>(D), x))); };
            const int x0 = clip(std::floor(std::min({A.x, B.x, C.x}))), x1 = clip(std::ceil(std::max({A.x, B.x, C.x})) + 1.f), y0 = clip(std::floor(std::min({A.y, B.y, C.y}))), y1 = clip(std::ceil(std::max({A.y, B.y, C.y})) + 1.f);
            for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
                const float X = static_cast<float>(x) + 0.5f, Y = static_cast<float>(y) + 0.5f;
                const float f = ((B.x - X) * (C.y - Y) - (B.y - Y) * (C.x - X)) / area, g = ((C.x - X) * (A.y - Y) - (C.y - Y) * (A.x - X)) / area, h = 1.f - f - g;
                if (f < 0.f || g < 0.f || h < 0.f) continue;
                float& z = dark[static_cast<size_t>(y) * D + static_cast<size_t>(x)];
                const float now = A.z * f + B.z * g + C.z * h;
                if (!(now < z)) continue;
                if (holes) {
                    float tex[4];
                    sample(*r.images[static_cast<size_t>(m.picture)], r.world.pictures[static_cast<size_t>(m.picture)], p.uv[ia][0] * f + p.uv[ib][0] * g + p.uv[ic][0] * h, p.uv[ia][1] * f + p.uv[ib][1] * g + p.uv[ic][1] * h, tex);
                    if (tex[3] * m.color[3] < m.cut) continue;
                }
                z = now;
            }
        }
    }
    for (const Pin& p : pins) if (p.px && p.opacity > 0.f) {  // as folhas também fazem sombra
        const Card c(sun, p.at);
        const Vec e = sun.point(p.at[0]), eu = sun.point(p.at[1]) - e, ev = sun.point(p.at[2]) - e;
        for (int y = 0; y < D; ++y) for (int x = 0; x < D; ++x) {
            float u, v, k[4];
            if (c.hit((static_cast<float>(x) + 0.5f) * 2.f / D - 1.f, (static_cast<float>(y) + 0.5f) * 2.f / D - 1.f, &u, &v) <= 0.f) continue;
            const float z = (e.z + eu.z * u + ev.z * v) * 0.5f + 0.5f;
            float& d = dark[static_cast<size_t>(y) * D + static_cast<size_t>(x)];
            if (!(z < d) || z < 0.f) continue;
            sampleCard(p, u, v, k);
            if (k[3] * p.opacity >= 0.5f) d = z;
        }
    }
    const auto sunny = [&](Vec p, Vec n) {
        const Vec q = sun.point(p + n * (light::kApart * r.reach));
        const float x = q.x * 0.5f + 0.5f, y = q.y * 0.5f + 0.5f, z = q.z * 0.5f + 0.5f;
        if (!(std::min({x, y, z}) >= 0.002f && std::max({x, y, z}) <= 0.998f)) return 1.f;
        const float fx = x * D - 0.5f, fy = y * D - 0.5f, ax = fx - std::floor(fx), ay = fy - std::floor(fy);
        const int ix = static_cast<int>(std::floor(fx)) - 1, iy = static_cast<int>(std::floor(fy)) - 1;
        float s = 0.f;  // 3 x 3 pontos, cada um a meio dos seus quatro
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i)
            if (z - 0.0006f <= dark[static_cast<size_t>(iy + j) * D + static_cast<size_t>(ix + i)]) s += (i == 0 ? 1.f - ax : i == 3 ? ax : 1.f) * (j == 0 ? 1.f - ay : j == 3 ? ay : 1.f);
        return s / 9.f;
    };
    const auto draw = [&](const world::Node& o, const world::Part& p) {
        static const world::Material plain;
        const world::Material& m = p.material >= 0 ? r.world.materials[static_cast<size_t>(p.material)] : plain;
        const auto has = [&](int i) { return (m.wrap > 0 || !p.uv.empty()) && there(i); };
        const Vec grow = o.place.size * (m.wrap > 0 ? 1.f / m.wrap : 1.f);  // a textura não estica com a peça
        const std::vector<Vec> at = r.world.points(o, p, v.pose);
        const Mat& place = v.pose[static_cast<size_t>(&o - r.world.nodes.data())];
        const bool bent = o.bones >= 0 && !p.bone.empty();
        const std::vector<Mat> by = bent ? r.world.bend(r.world.bones[static_cast<size_t>(o.bones)], v.pose) : std::vector<Mat>{};
        const auto normalOf = [&](uint32_t i) {
            if (!bent) return place.face(p.normal[i]);
            Vec n;
            for (size_t k = 0; k < 4; ++k) if (p.weight[i][k] > 0) n = n + (by[p.bone[i][k]].point(p.normal[i]) - by[p.bone[i][k]].point({})) * p.weight[i][k];
            return world::unit(n);
        };
        const Vec a = place.point({1, 0, 0}) - place.point({}), b = place.point({0, 1, 0}) - place.point({}), c = place.point({0, 0, 1}) - place.point({});
        const bool turned = (!bent && world::dot(world::cross(a, b), c) < 0) != v.mirrored;
        for (size_t t = 0; t + 2 < p.index.size(); t += 3) {
            Corner q[4];
            int n = 0;
            Corner in[3];
            float ws[3];
            for (size_t k = 0; k < 3; ++k) {
                const uint32_t i = p.index[t + k];
                Corner& z = in[k];
                z.at = at[i]; z.normal = normalOf(i); z.raw = p.at[i]; z.face = p.normal[i];
                ws[k] = clipW(z.at);
                for (size_t j = 0; j < 2; ++j) z.uv[j] = p.uv.empty() ? 0.f : p.uv[i][j];
                for (size_t j = 0; j < 4; ++j) z.tint[j] = p.tint.empty() ? 1.f : p.tint[i][j];
            }
            for (int k = 0; k < 3; ++k) {  // corta o que está atrás da câmara
                const int e = (k + 1) % 3;
                if (ws[k] >= least) q[n++] = in[k];
                if ((ws[k] >= least) != (ws[e] >= least)) {
                    const float u = (least - ws[k]) / (ws[e] - ws[k]);
                    Corner z;
                    z.at = in[k].at + (in[e].at - in[k].at) * u; z.normal = in[k].normal + (in[e].normal - in[k].normal) * u;
                    z.raw = in[k].raw + (in[e].raw - in[k].raw) * u; z.face = in[k].face + (in[e].face - in[k].face) * u;
                    for (int j = 0; j < 2; ++j) z.uv[j] = in[k].uv[j] + (in[e].uv[j] - in[k].uv[j]) * u;
                    for (int j = 0; j < 4; ++j) z.tint[j] = in[k].tint[j] + (in[e].tint[j] - in[k].tint[j]) * u;
                    q[n++] = z;
                }
            }
            for (int k = 0; k < n; ++k) {
                const Vec e = q[k].at;
                q[k].w = 1.f / std::max(least * 0.5f, clipW(e));
                q[k].x = ((to.m[0] * e.x + to.m[4] * e.y + to.m[8] * e.z + to.m[12]) * q[k].w + 1.f) * 0.5f * static_cast<float>(W);
                q[k].y = ((to.m[1] * e.x + to.m[5] * e.y + to.m[9] * e.z + to.m[13]) * q[k].w + 1.f) * 0.5f * static_cast<float>(H);
            }
            for (int k = 2; k < n; ++k) {
                const Corner &A = q[0], &B = q[k - 1], &C = q[k];
                const float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
                if (area == 0.f || !std::isfinite(area)) continue;
                const bool front = (area < 0.f) != turned;  // o Y da imagem é para baixo
                if (!front && !m.bothSides) continue;
                const int x0 = static_cast<int>(std::max(0.f, std::floor(std::min({A.x, B.x, C.x})))), x1 = static_cast<int>(std::min(static_cast<float>(W), std::ceil(std::max({A.x, B.x, C.x})) + 1.f));
                const int y0 = static_cast<int>(std::max(0.f, std::floor(std::min({A.y, B.y, C.y})))), y1 = static_cast<int>(std::min(static_cast<float>(H), std::ceil(std::max({A.y, B.y, C.y})) + 1.f));
                for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
                    const float X = static_cast<float>(x) + 0.5f, Y = static_cast<float>(y) + 0.5f;
                    float f = ((B.x - X) * (C.y - Y) - (B.y - Y) * (C.x - X)) / area, g = ((C.x - X) * (A.y - Y) - (C.y - Y) * (A.x - X)) / area, h = 1.f - f - g;
                    if (f < 0.f || g < 0.f || h < 0.f) continue;
                    f *= A.w; g *= B.w; h *= C.w;
                    const float deep = f + g + h;
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
                    if (deep < near[i]) continue;
                    f /= deep; g /= deep; h /= deep;
                    float k4[4], tex[4] = {1, 1, 1, 1};
                    float tu = A.uv[0] * f + B.uv[0] * g + C.uv[0] * h, tv = A.uv[1] * f + B.uv[1] * g + C.uv[1] * h;
                    Vec turned3;  // para onde está virada, sem o que a peça estica
                    int side = -1;
                    if (m.wrap > 0) {
                        const Vec q = A.raw * f + B.raw * g + C.raw * h, w3 = A.face * f + B.face * g + C.face * h;
                        const std::array<float, 2> uv = world::wrapped({q.x * grow.x, q.y * grow.y, q.z * grow.z}, turned3 = world::unit(Vec{w3.x / grow.x, w3.y / grow.y, w3.z / grow.z}), &side);
                        tu = uv[0]; tv = uv[1];
                    }
                    const auto look = [&](int which, float* to4) { if (!has(which)) return false; sample(*r.images[static_cast<size_t>(which)], r.world.pictures[static_cast<size_t>(which)], tu, tv, to4); return true; };
                    look(m.picture, tex);
                    const float veiled = m.smoke ? tex[0] : 1.f;
                    if (m.smoke) tex[0] = tex[1] = tex[2] = tex[3] = 1.f;
                    for (size_t j = 0; j < 4; ++j) k4[j] = m.color[j] * tex[j] * (A.tint[j] * f + B.tint[j] * g + C.tint[j] * h);
                    if (k4[3] < m.cut) continue;
                    if (!m.glass) k4[3] = 1.f;
                    if (!m.flat) {
                        Vec e = world::unit(A.normal * f + B.normal * g + C.normal * h);
                        const Vec here = A.at * f + B.at * g + C.at * h;
                        if (m.smoke) k4[3] *= light::veil(e, world::unit(v.eye - here), veiled);
                        const float sun1 = sunny(here, front ? e : e * -1.f);
                        float finish[4] = {1, 1, 1, 1}, shade[4] = {1, 1, 1, 1}, bump[4];
                        look(m.finish, finish);
                        look(m.shade, shade);
                        if (side >= 0 && look(m.bump, bump)) {
                            const float bx = (bump[0] * 2 - 1) * m.bumpy, by = (bump[1] * 2 - 1) * m.bumpy, bz = bump[2] * 2 - 1;
                            const Vec q = side == 0 ? Vec{turned3.x * bz, turned3.y + by, turned3.z + bx} : side == 1 ? Vec{turned3.x + bx, turned3.y * bz, turned3.z - by} : Vec{turned3.x + bx, turned3.y + by, turned3.z * bz};
                            e = place.face({q.x * grow.x, q.y * grow.y, q.z * grow.z});
                        } else if (side < 0 && look(m.bump, bump)) {
                            const Vec x = B.at - A.at, y = C.at - A.at, u = world::cross(y, e), w = world::cross(e, x);
                            const float s = world::dot(e, world::cross(x, y)) < 0.f ? -1.f : 1.f, a0 = B.uv[0] - A.uv[0], a1 = B.uv[1] - A.uv[1], b0 = C.uv[0] - A.uv[0], b1 = C.uv[1] - A.uv[1];
                            const float up[3] = {(bump[0] * 2 - 1) * m.bumpy, (bump[1] * 2 - 1) * m.bumpy, bump[2] * 2 - 1};
                            e = light::raised(e, (u * a0 + w * b0) * s, (u * a1 + w * b1) * s, up);
                        }
                        if (!front) e = e * -1.f;
                        const Vec back = world::unit(v.eye - here);
                        float more[3] = {0, 0, 0};
                        if (many) light::lamps(lamps, many, k4, m.metal * finish[2], m.rough * finish[1], here, e, back, more);
                        light::shade(mood, k4, m.metal * finish[2], m.rough * finish[1], 1.f + (shade[0] - 1.f) * m.corners, sun1, e, back);
                        for (size_t j = 0; j < 3; ++j) k4[j] += more[j];
                        if (r.world.sky) {
                            const Vec d = here - v.eye;
                            const float u = 1.f - std::exp(-mood.mist * std::sqrt(world::dot(d, d)) / (r.reach * 20.f));
                            for (size_t j = 0; j < 3; ++j) k4[j] += (mood.edge[j] - k4[j]) * u;
                        }
                    }
                    float lamp[4] = {1, 1, 1, 1};
                    look(m.lamp, lamp);
                    for (size_t j = 0; j < 3; ++j) k4[j] += m.glow[j] * lamp[j];
                    if (!m.flat) light::develop(k4);
                    for (size_t j = 0; j < 3; ++j) k4[j] = shown(k4[j]);
                    if (!m.glass) near[i] = deep;
                    for (size_t j = 0; j < 4; ++j) ink[i * 4 + j] = (j < 3 ? k4[j] : 1.f) * k4[3] + ink[i * 4 + j] * (1.f - k4[3]);
                }
            }
        }
    };
    const auto card = [&](const Pin& p) {
        const Card c(to, p.at);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            float u, v, k[4];
            const float t = c.hit((static_cast<float>(x) + 0.5f) * 2.f / static_cast<float>(W) - 1.f, (static_cast<float>(y) + 0.5f) * 2.f / static_cast<float>(H) - 1.f, &u, &v);
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
            if (t <= 0.f || t < near[i]) continue;
            sampleCard(p, u, v, k);
            for (size_t j = 0; j < 4; ++j) ink[i * 4 + j] = k[j] * p.opacity + ink[i * 4 + j] * (1.f - k[3] * p.opacity);
        }
    };
    struct Thin { const world::Node* node; const world::Part* part; const Pin* pin; };
    std::vector<std::pair<float, Thin>> clear;
    for (const world::Node& o : r.world.nodes) if (o.mesh >= 0) for (const world::Part& p : r.world.meshes[static_cast<size_t>(o.mesh)]->parts) {
        if (p.material < 0 || !r.world.materials[static_cast<size_t>(p.material)].glass) { draw(o, p); continue; }
        Vec low = p.at[0], high = low;
        for (const Vec e : p.at) { low = {std::min(low.x, e.x), std::min(low.y, e.y), std::min(low.z, e.z)}; high = {std::max(high.x, e.x), std::max(high.y, e.y), std::max(high.z, e.z)}; }
        clear.push_back({v.back.point(v.pose[static_cast<size_t>(&o - r.world.nodes.data())].point((low + high) * 0.5f)).z, {&o, &p, nullptr}});
    }
    for (const Pin& p : pins) if (p.px && p.opacity > 0.f) clear.push_back({-p.deep * v.plane, {nullptr, nullptr, &p}});
    std::stable_sort(clear.begin(), clear.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& c : clear) if (c.second.pin) card(*c.second.pin); else draw(*c.second.node, *c.second.part);
    if (r.world.sky) {  // o céu, por trás de tudo
        const float up = std::tan(v.yfov * 0.5f), wide = up * static_cast<float>(width) / static_cast<float>(height);
        const Mat out3 = world::inverse(v.back);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            float* const q = &ink[(static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)) * 4];
            if (q[3] >= 1.f) continue;
            const Vec d{((static_cast<float>(x) + 0.5f) / static_cast<float>(W) * 2.f - 1.f) * wide, (1.f - (static_cast<float>(y) + 0.5f) / static_cast<float>(H) * 2.f) * up, -1.f};
            float c[3];
            light::sky(mood, world::unit(out3.point(d) - out3.point({})), c);
            light::develop(c);
            for (size_t j = 0; j < 3; ++j) q[j] += shown(c[j]) * (1.f - q[3]);
            q[3] = 1.f;
        }
    }
    std::vector<uint8_t> out(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) for (size_t c = 0; c < 4; ++c) {
        float sum = 0.f;
        for (int j = 0; j < kFine; ++j) for (int i = 0; i < kFine; ++i) sum += ink[(static_cast<size_t>(y * kFine + j) * static_cast<size_t>(W) + static_cast<size_t>(x * kFine + i)) * 4 + c];
        out[(static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4 + c] = static_cast<uint8_t>(sum / (kFine * kFine) * 255.f + 0.5f);
    }
    return out;
}
inline void portrait(Ready& r) {
    Shot s;
    s.fw = static_cast<float>(Ready::kFaceW); s.fh = static_cast<float>(Ready::kFaceH);
    r.face = paint(r, s, Ready::kFaceW, Ready::kFaceH);
    for (size_t i = 0; i < r.face.size(); i += 4) { for (size_t k = 0; k < 3; ++k) r.face[i + k] = static_cast<uint8_t>(r.face[i + k] + 255 - r.face[i + 3]); r.face[i + 3] = 255; }
}

}  // namespace studio::scenery
