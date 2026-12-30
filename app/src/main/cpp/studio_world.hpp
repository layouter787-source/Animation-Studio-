// Um cenário 3D em memória, venha ele do formato que vier: as peças, os materiais, quem está dentro de quem, os ossos, a câmara e a animação.
// Só contas, sem ecrã nem ficheiros. Y para cima, mão direita, metros e segundos, como no glTF; as matrizes guardam-se por colunas.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace studio::world {

struct Vec { float x = 0, y = 0, z = 0; };
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec unit(Vec a) { const float n = std::sqrt(dot(a, a)); return n > 1e-20f ? a * (1.f / n) : Vec{0, 1, 0}; }
/** Uma rotação (quaternião). */
struct Turn { float x = 0, y = 0, z = 0, w = 1; };
inline Turn unit(Turn q) { const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); return n > 1e-20f ? Turn{q.x / n, q.y / n, q.z / n, q.w / n} : Turn{}; }
/** A meio caminho, pelo lado mais curto. */
inline Turn mix(Turn a, Turn b, float t) {
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0) { b = {-b.x, -b.y, -b.z, -b.w}; d = -d; }
    float u = 1 - t, v = t;
    if (d < 0.9995f) { const float o = std::acos(d), s = std::sin(o); u = std::sin((1 - t) * o) / s; v = std::sin(t * o) / s; }
    return unit(Turn{a.x * u + b.x * v, a.y * u + b.y * v, a.z * u + b.z * v, a.w * u + b.w * v});
}

struct Mat {
    std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    Vec point(Vec p) const { return {m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13], m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]}; }
    Vec way(Vec p) const { return {m[0] * p.x + m[4] * p.y + m[8] * p.z, m[1] * p.x + m[5] * p.y + m[9] * p.z, m[2] * p.x + m[6] * p.y + m[10] * p.z}; }
    /** Para que lado fica virada uma face, mesmo com escalas diferentes em cada eixo. */
    Vec face(Vec n) const {
        const Vec a{m[0], m[1], m[2]}, b{m[4], m[5], m[6]}, c{m[8], m[9], m[10]};
        const Vec r = cross(b, c) * n.x + cross(c, a) * n.y + cross(a, b) * n.z;
        return unit(dot(cross(a, b), c) < 0 ? r * -1.f : r);
    }
};
inline Mat operator*(const Mat& a, const Mat& b) {
    Mat r;
    for (size_t c = 0; c < 4; ++c) for (size_t l = 0; l < 4; ++l) {
        float s = 0;
        for (size_t k = 0; k < 4; ++k) s += a.m[k * 4 + l] * b.m[c * 4 + k];
        r.m[c * 4 + l] = s;
    }
    return r;
}
/** O contrário de um lugar (rotação, escala e sítio; não serve para a lente). */
inline Mat inverse(const Mat& a) {
    const Vec x{a.m[0], a.m[1], a.m[2]}, y{a.m[4], a.m[5], a.m[6]}, z{a.m[8], a.m[9], a.m[10]}, t{a.m[12], a.m[13], a.m[14]};
    const float d = dot(cross(x, y), z), k = std::fabs(d) > 1e-30f ? 1 / d : 0;
    const Vec r0 = cross(y, z) * k, r1 = cross(z, x) * k, r2 = cross(x, y) * k;
    Mat o;
    o.m = {r0.x, r1.x, r2.x, 0, r0.y, r1.y, r2.y, 0, r0.z, r1.z, r2.z, 0, -dot(r0, t), -dot(r1, t), -dot(r2, t), 1};
    return o;
}
/** Onde está uma coisa dentro da que a contém. */
struct Place {
    Vec at;
    Turn turn;
    Vec size{1, 1, 1};
    Mat matrix() const {
        const Turn q = unit(turn);
        const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
        Mat r;
        r.m = {(1 - 2 * (yy + zz)) * size.x, 2 * (xy + wz) * size.x, 2 * (xz - wy) * size.x, 0, 2 * (xy - wz) * size.y, (1 - 2 * (xx + zz)) * size.y, 2 * (yz + wx) * size.y, 0,
               2 * (xz + wy) * size.z, 2 * (yz - wx) * size.z, (1 - 2 * (xx + yy)) * size.z, 0, at.x, at.y, at.z, 1};
        return r;
    }
};
/** O lugar que está numa matriz (sem o que ela torça). */
inline Place placeOf(const Mat& a) {
    Vec x{a.m[0], a.m[1], a.m[2]}, y{a.m[4], a.m[5], a.m[6]}, z{a.m[8], a.m[9], a.m[10]};
    Place p;
    p.at = {a.m[12], a.m[13], a.m[14]};
    p.size = {std::sqrt(dot(x, x)), std::sqrt(dot(y, y)), std::sqrt(dot(z, z))};
    if (dot(cross(x, y), z) < 0) p.size.x = -p.size.x;
    const auto over = [](Vec v, float k) { return std::fabs(k) > 1e-20f ? v * (1 / k) : Vec{}; };
    x = over(x, p.size.x); y = over(y, p.size.y); z = over(z, p.size.z);
    const float t = x.x + y.y + z.z;
    if (t > 0) { const float s = std::sqrt(t + 1) * 2; p.turn = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4}; }
    else if (x.x > y.y && x.x > z.z) { const float s = std::sqrt(1 + x.x - y.y - z.z) * 2; p.turn = {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s}; }
    else if (y.y > z.z) { const float s = std::sqrt(1 + y.y - x.x - z.z) * 2; p.turn = {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s}; }
    else { const float s = std::sqrt(1 + z.z - x.x - y.y) * 2; p.turn = {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s}; }
    p.turn = unit(p.turn);
    return p;
}

struct Picture { std::vector<uint8_t> file; bool smooth = true, repeatX = true, repeatY = true; bool plain = false; };  // [plain]: são números, e não cores
struct Material {
    std::string name;
    std::array<float, 4> color{1, 1, 1, 1};  // linear, como no glTF
    std::array<float, 3> glow{0, 0, 0};
    std::array<float, 3> body{1, 1, 1};      // a cor da imagem no meio de tudo, para quando ela não se pode pôr
    int picture = -1;
    float metal = 0.f, rough = 0.75f;        // PBR: de 0 a 1
    float bumpy = 1.f, corners = 1.f;        // quanto conta o relevo, e a sombra dos cantos
    int finish = -1, bump = -1, shade = -1, lamp = -1;  // imagens: rugosidade (verde) e metal (azul); relevo; sombra dos cantos (vermelho); brilho próprio
    bool bothSides = false, flat = false;    // flat: a cor tal e qual, sem luz
    float cut = 0;                           // abaixo desta opacidade não se pinta (0 = não corta)
    bool glass = false;                      // deixa ver o que está atrás
    bool smoke = false;                      // é fumo: desfaz-se na beira, e a imagem da cor diz quanto tapa
    float wrap = 0;                          // > 0: as imagens embrulham a peça, vindas dos três lados, e repetem-se ao fim deste tamanho
};
/** Embrulhar: por qual dos três lados se olha para um ponto virado para [n], e onde cai ele na imagem. */
inline std::array<float, 2> wrapped(Vec p, Vec n, int* side) {
    const float x = std::fabs(n.x), y = std::fabs(n.y), z = std::fabs(n.z);
    *side = x > y && x > z ? 0 : y >= z ? 1 : 2;
    return *side == 0 ? std::array<float, 2>{p.z, -p.y} : *side == 1 ? std::array<float, 2>{p.x, p.z} : std::array<float, 2>{p.x, -p.y};
}
/** Triângulos com um só material. As listas que não vierem ficam vazias. */
struct Part {
    std::vector<Vec> at, normal;
    std::vector<std::array<float, 2>> uv;
    std::vector<std::array<float, 4>> tint;
    std::vector<std::array<uint16_t, 4>> bone;
    std::vector<std::array<float, 4>> weight;
    std::vector<uint32_t> index;             // três por triângulo
    int material = -1;
};
struct Mesh { std::string name; std::vector<Part> parts; };
struct Bones { std::vector<int> nodes; std::vector<Mat> rest; };
struct Lens { float yfov = 0.8f, near = 0.05f, far = 0, high = 0; };  // high > 0: sem perspetiva, com esta meia altura
struct Node {
    std::string name;
    int parent = -1, mesh = -1, bones = -1, lens = -1;
    Place place;
};
/** O que mexe numa coisa ao longo do tempo. */
struct Track {
    enum What : uint8_t { At, Turned, Sized };
    enum How : uint8_t { Step, Line, Curve };
    int node = -1;
    What what = At;
    How how = Line;
    std::vector<float> times;                // por ordem
    std::vector<std::array<float, 4>> values;  // um por instante; em Curve três: a tangente que chega, o valor e a que sai
    std::array<float, 4> read(float t) const {
        const size_t n = times.size(), each = how == Curve ? 3 : 1;
        const auto val = [&](size_t i) { return values[i * each + (each == 3 ? 1 : 0)]; };
        if (t <= times.front()) return val(0);
        if (t >= times.back()) return val(n - 1);
        const size_t b = static_cast<size_t>(std::upper_bound(times.begin(), times.end(), t) - times.begin()), a = b - 1;
        const float d = times[b] - times[a], u = d > 0 ? (t - times[a]) / d : 0;
        const std::array<float, 4> p = val(a), q = val(b);
        if (how == Step) return p;
        std::array<float, 4> r{};
        if (how == Curve) {
            const std::array<float, 4>&out = values[a * 3 + 2], &in = values[b * 3];
            const float u2 = u * u, u3 = u2 * u;
            for (size_t i = 0; i < 4; ++i) r[i] = (2 * u3 - 3 * u2 + 1) * p[i] + d * (u3 - 2 * u2 + u) * out[i] + (3 * u2 - 2 * u3) * q[i] + d * (u3 - u2) * in[i];
        } else if (what == Turned) {
            const Turn m = mix(Turn{p[0], p[1], p[2], p[3]}, Turn{q[0], q[1], q[2], q[3]}, u);
            r = {m.x, m.y, m.z, m.w};
        } else for (size_t i = 0; i < 4; ++i) r[i] = p[i] + (q[i] - p[i]) * u;
        return r;
    }
};
struct Clip { std::string name; std::vector<Track> tracks; float length = 0; };

struct World {
    std::vector<Picture> pictures;
    std::vector<Material> materials;
    std::vector<std::shared_ptr<const Mesh>> meshes;  // partilhadas: a mesma peça noutra cena não se copia
    std::vector<Bones> bones;
    std::vector<Lens> lenses;
    std::vector<Node> nodes;                 // só os que se veem; quem contém vem sempre antes
    std::vector<Clip> clips;
    int mood = 0;                            // o ambiente de luz (studio_light.hpp)
    bool sky = false, lamps = false, cinema = false;  // pinta-se o céu; o que tem luz própria ilumina o resto; brilho, sombra de contacto e movimento

    size_t triangles() const { size_t n = 0; for (const Node& o : nodes) if (o.mesh >= 0) for (const Part& p : meshes[static_cast<size_t>(o.mesh)]->parts) n += p.index.size() / 3; return n; }
    /**
     * As animações que tocam juntas. Há programas que fazem uma por objeto (são todas a mesma cena) e outros várias para o mesmo boneco (andar, correr):
     * juntam-se as que não mexem no que outra já mexe, a começar em [first].
     */
    std::vector<int> together(int first = 0) const {
        std::vector<int> out;
        std::set<int> busy;
        for (size_t k = 0; k < clips.size(); ++k) {
            const size_t i = (static_cast<size_t>(std::max(0, first)) + k) % clips.size();
            if (std::any_of(clips[i].tracks.begin(), clips[i].tracks.end(), [&](const Track& t) { return busy.count(t.node) != 0; })) continue;
            for (const Track& t : clips[i].tracks) busy.insert(t.node);
            out.push_back(static_cast<int>(i));
        }
        return out;
    }
    float length(int first = 0) const { float n = 0; for (const int i : together(first)) n = std::max(n, clips[static_cast<size_t>(i)].length); return n; }
    /** Onde está cada coisa no instante [t] (segundos). */
    std::vector<Mat> pose(float t, int first = 0) const {
        std::vector<Place> now(nodes.size());
        for (size_t i = 0; i < nodes.size(); ++i) now[i] = nodes[i].place;
        for (const int c : together(first)) for (const Track& k : clips[static_cast<size_t>(c)].tracks) {
            const std::array<float, 4> v = k.read(t);
            Place& p = now[static_cast<size_t>(k.node)];
            if (k.what == Track::At) p.at = {v[0], v[1], v[2]}; else if (k.what == Track::Sized) p.size = {v[0], v[1], v[2]}; else p.turn = {v[0], v[1], v[2], v[3]};
        }
        std::vector<Mat> out(nodes.size());
        for (size_t i = 0; i < nodes.size(); ++i) out[i] = nodes[i].parent < 0 ? now[i].matrix() : out[static_cast<size_t>(nodes[i].parent)] * now[i].matrix();
        return out;
    }
    /** Para onde cada osso de [b] leva os vértices, no cenário. */
    std::vector<Mat> bend(const Bones& b, const std::vector<Mat>& pose) const {
        std::vector<Mat> out(b.nodes.size());
        for (size_t i = 0; i < out.size(); ++i) out[i] = pose[static_cast<size_t>(b.nodes[i])] * b.rest[i];
        return out;
    }
    /** Os vértices de uma parte tal como estão no cenário. */
    std::vector<Vec> points(const Node& o, const Part& p, const std::vector<Mat>& pose) const {
        std::vector<Vec> out(p.at.size());
        const size_t me = static_cast<size_t>(&o - nodes.data());
        if (o.bones < 0 || p.bone.empty()) { for (size_t i = 0; i < out.size(); ++i) out[i] = pose[me].point(p.at[i]); return out; }
        const std::vector<Mat> by = bend(bones[static_cast<size_t>(o.bones)], pose);
        for (size_t i = 0; i < out.size(); ++i) for (size_t k = 0; k < 4; ++k) if (p.weight[i][k] > 0) out[i] = out[i] + by[p.bone[i][k]].point(p.at[i]) * p.weight[i][k];
        return out;
    }
    struct Box { Vec low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f}; bool empty() const { return low.x > high.x; } };
    Box box(const std::vector<Mat>& pose) const {
        Box b;
        for (const Node& o : nodes) if (o.mesh >= 0) for (const Part& p : meshes[static_cast<size_t>(o.mesh)]->parts) for (const Vec v : points(o, p, pose)) {
            b.low = {std::min(b.low.x, v.x), std::min(b.low.y, v.y), std::min(b.low.z, v.z)};
            b.high = {std::max(b.high.x, v.x), std::max(b.high.y, v.y), std::max(b.high.z, v.z)};
        }
        return b;
    }
};

/** Faces sem direção: cada triângulo fica com a sua, e os vértices deixam de ser partilhados (vê-se facetado, como manda o glTF). */
inline void facet(Part& p) {
    if (!p.normal.empty()) return;
    Part q;
    q.material = p.material;
    const auto each = [&](auto& to, const auto& from) { if (from.empty()) return; to.reserve(p.index.size()); for (const uint32_t i : p.index) to.push_back(from[i]); };
    each(q.at, p.at); each(q.uv, p.uv); each(q.tint, p.tint); each(q.bone, p.bone); each(q.weight, p.weight);
    q.normal.resize(q.at.size());
    q.index.resize(q.at.size());
    for (size_t i = 0; i < q.index.size(); ++i) q.index[i] = static_cast<uint32_t>(i);
    for (size_t i = 0; i + 2 < q.at.size(); i += 3) q.normal[i] = q.normal[i + 1] = q.normal[i + 2] = unit(cross(q.at[i + 1] - q.at[i], q.at[i + 2] - q.at[i]));
    p = std::move(q);
}

/** O que se diz a quem abriu um ficheiro que não dá. */
enum class Trouble : int { None, Broken, Packed, Missing, Empty, Huge };
struct Loaded { std::shared_ptr<const World> world; Trouble trouble = Trouble::None; };
constexpr size_t kMostTriangles = 2000000, kMostVertices = 4000000;

}  // namespace studio::world
