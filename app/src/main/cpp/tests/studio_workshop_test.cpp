// O ecrã de modelar em 3D, com os dedos de quem usa a app: pôr formas, escolher, mexer nas pegas, as ferramentas, desfazer e a câmara.
// Com [letra] [pasta], guarda imagens do ecrã sem placa gráfica.
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#include "studio_workshop.hpp"
using namespace studio;
using namespace studio::ui::workshop;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
namespace {
constexpr int W = 1640, H = 720;
struct Hand {
    Workshop& w;
    int64_t t = 1000;
    void tap(float x, float y) { w.touch(app::Down, 0, x, y, t += 400); w.touch(app::Up, 0, x, y, t += 30); }
    /** Toca numa ferramenta; se está guardada, abre primeiro o que a guarda. */
    bool key(Act a, int i = 0, float k = 0.5f) {
        for (int n = 0; n < 4; ++n) {
            const auto z = w.wayTo(a, i);
            if (z.box.w <= 0) return false;
            tap(z.box.x + z.box.w * k, z.box.y + z.box.h * 0.5f);
            if (z.act == a && z.i == i) return true;
        }
        return false;
    }
    void drag(float x, float y, float dx, float dy, int n = 8) {
        w.touch(app::Down, 0, x, y, t += 400);
        for (int i = 1; i <= n; ++i) w.touch(app::Move, 0, x + dx * static_cast<float>(i) / static_cast<float>(n), y + dy * static_cast<float>(i) / static_cast<float>(n), t += 16);
        w.touch(app::Up, 0, x + dx, y + dy, t += 16);
    }
    void taps(int n) { t += 400; for (int i = 0; i < n; ++i) w.touch(app::Down, i, 700.f + 80.f * static_cast<float>(i), 250, t += 5); for (int i = 0; i < n; ++i) w.touch(app::Up, i, 700.f + 80.f * static_cast<float>(i), 250, t += 5); }
    /** Onde está no ecrã um ponto do mundo. */
    std::pair<float, float> at(Vec p) const { float x, y; w.lens().project(p, &x, &y); return {x, y}; }
    void tapAt(Vec p) { const auto q = at(p); tap(q.first, q.second); }
};
void shot(Workshop& w, const std::string& dir, const char* name) {
    if (dir.empty()) return;
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4), top(px.size());
    w.drawPlain(px.data(), W * 4);
    w.draw(top.data(), W * 4);
    std::FILE* f = std::fopen((dir + "/" + name + ".ppm").c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (size_t i = 0; i < px.size(); i += 4) for (size_t c = 0; c < 3; ++c) std::fputc(top[i + c] + px[i + c] * (255 - top[i + 3]) / 255, f);
    std::fclose(f);
}
const Mesh& mesh(const Workshop& w) { return *w.bench().scene().things[0].mesh; }
bool near(float a, float b, float e = 0.02f) { return std::fabs(a - b) < e; }
}  // namespace

int main(int argc, char** argv) {
    float density = 2.f;
    font::Font font;
    if (argc > 1) { if (!font.load(argv[1])) return 2; }
    const std::string dir = argc > 2 ? argv[2] : "";
    Workshop w(density, font);
    w.layout(W, H);
    w.open({}, {});
    Hand h{w};
    OK(w.on() && w.sight().is && w.portrait(64, 36)().size() == 64 * 36 * 4);
    shot(w, dir, "vazio");
    OK(h.key(Act::Add) && w.panel() == Open::Add);
    shot(w, dir, "formas");
    OK(h.key(Act::Shape, 0) && w.panel() == Open::None && w.bench().scene().things.size() == 1 && w.chosen().size() == 1);
    shot(w, dir, "cubo");

    // os nomes dos eixos: Z para cima, X para a frente, Y para o lado, e nas filas por ordem
    for (int i = 0; i < 3; ++i) { const Vec a = axisOf(i); OK(kAxisName[i] == (a.y > 0 ? 'Z' : a.z > 0 ? 'X' : 'Y') && kAxisRow[i] == kAxisName[i] - 'X'); }
    OK(near(dot(cross(axisOf(2), axisOf(0)), axisOf(1)), 1.f));  // continua a ser da mão direita

    // cada seta leva só no seu eixo, e o que se leva fica debaixo do dedo
    for (int i = 0; i < 3; ++i) {
        const Vec c = w.bench().scene().things[0].place.at;
        const float r = w.lens().unit(c) * 74.f * density;
        const auto a = h.at(c + axisOf(i) * r), b = h.at(c + axisOf(i) * (r + 0.7f));
        h.drag(a.first, a.second, b.first - a.first, b.second - a.second);
        const Vec d = w.bench().scene().things[0].place.at - c;
        for (int k = 0; k < 3; ++k) OK(near(k == 0 ? d.x : k == 1 ? d.y : d.z, k == i ? 0.7f : 0.f, 0.03f));
        OK(!w.bench().holding());
    }
    h.taps(2); h.taps(2); h.taps(2);
    OK(near(w.bench().scene().things[0].place.at.x, 0) && near(w.bench().scene().things[0].place.at.y, 0.5f));
    h.taps(3);
    OK(near(w.bench().scene().things[0].place.at.x, 0.7f));
    h.taps(2);

    // cada eixo acaba numa ponta que se vê e se apanha: uma seta para mover, um cubo para esticar
    for (int tool = 0; tool < 3; ++tool) {
        OK(h.key(Act::Tool, tool));
        size_t red = 0;
        for (const auto& f : w.sight().tool->fills) red += (f.color >> 16 & 255) > (f.color & 255) + 60;
        OK(red > 1);
        shot(w, dir, tool == 0 ? "pega_mover" : tool == 1 ? "pega_rodar" : "pega_escalar");
        if (tool == 1) continue;
        const auto before = w.bench().scene().things[0].place;
        const float r = w.lens().unit(before.at) * 74.f * density;
        const auto a = h.at(before.at + axisOf(0) * (r * 1.25f)), b = h.at(before.at + axisOf(0) * (r * 1.25f + 0.5f));
        h.drag(a.first, a.second, b.first - a.first, b.second - a.second);
        const auto after = w.bench().scene().things[0].place;
        OK(tool == 0 ? after.at.x > before.at.x + 0.3f : after.size.x > before.size.x * 1.2f && near(after.size.y, before.size.y));
        h.taps(2);
    }
    // rodar: um quarto de volta no aro do Y, para o lado do dedo; e escalar
    OK(h.key(Act::Tool, 1));
    {
        const Vec c = w.bench().scene().things[0].place.at;
        const Lens l = w.lens();
        const float r = l.unit(c) * 74.f * density;
        const auto on = [&](float a) { return h.at(c + Vec{std::sin(a), 0, std::cos(a)} * r); };
        const float a0 = w.eye().turn + 0.15f;
        const auto p = on(a0);
        w.touch(app::Down, 0, p.first, p.second, h.t += 400);
        for (int i = 1; i <= 20; ++i) { const auto q = on(a0 + 0.6f * static_cast<float>(i) / 20.f); w.touch(app::Move, 0, q.first, q.second, h.t += 16); }
        shot(w, dir, "rodar");
        const auto q = on(a0 + 0.6f);
        w.touch(app::Up, 0, q.first, q.second, h.t += 16);
        const world::Turn u = w.bench().scene().things[0].place.turn;
        OK(u.y > 0.1f && near(u.x, 0) && near(u.z, 0));
        h.taps(2);
    }
    OK(h.key(Act::Tool, 2));
    {
        const Vec c = w.bench().scene().things[0].place.at;
        const float r = w.lens().unit(c) * 74.f * density;
        const auto a = h.at(c + Vec{0, r, 0}), b = h.at(c + Vec{0, r * 1.5f, 0});
        h.drag(a.first, a.second, b.first - a.first, b.second - a.second);
        const Vec s = w.bench().scene().things[0].place.size;
        OK(near(s.x, 1) && near(s.y, 1.5f, 0.06f) && near(s.z, 1));
        h.taps(2);
    }
    OK(h.key(Act::Tool, 0));

    // a face de cima, extrudida
    OK(h.key(Act::Mode, 3) && w.mode() == Mode::Side);
    h.tapAt({0, 1, 0});
    OK(w.picked().sides.size() == 1 && near(solid::normal(mesh(w), mesh(w).faces[static_cast<size_t>(*w.picked().sides.begin())]).y, 1));
    shot(w, dir, "face");
    OK(h.key(Act::Extrude) && w.panel() == Open::Work && w.bench().holding());
    OK(h.key(Act::Amount, 0, 0.7f));
    shot(w, dir, "extrudar");
    OK(!h.key(Act::Trash) && h.key(Act::Done) && w.panel() == Open::None && !w.bench().holding());
    OK(mesh(w).faces.size() == 10 && solid::closed(mesh(w)) && solid::volume(mesh(w)) > 1.01f);
    // desistir com o botão de voltar deixa tudo como estava
    const size_t faces = mesh(w).faces.size();
    OK(h.key(Act::Inset) && mesh(w).faces.size() > faces && w.back() && mesh(w).faces.size() == faces && w.picked().sides.size() == 1);
    // cortar em anel, a partir de uma aresta de pé
    OK(h.key(Act::Mode, 2));
    h.tap(W * 0.93f, H * 0.75f);
    OK(w.picked().empty());
    h.tapAt({0.5f, 0.45f, 0.5f});
    OK(w.picked().lines.size() == 1);
    OK(h.key(Act::Cut) && h.key(Act::Done) && mesh(w).faces.size() == 14 && solid::closed(mesh(w)) && w.picked().lines.size() == 4);
    shot(w, dir, "cortar");
    // um ponto, com Vários: junta-se
    OK(h.key(Act::Mode, 1) && w.picked().points.size() == 4);
    shot(w, dir, "pontos");
    const size_t points = mesh(w).at.size();
    OK(h.key(Act::Join) && mesh(w).at.size() == points - 3 && w.picked().points.size() == 1);
    h.taps(2);
    OK(mesh(w).at.size() == points);
    // o que está atrás não se escolhe
    if (h.key(Act::All) && !w.picked().empty()) h.key(Act::All);
    h.tapAt({-0.5f, 0, -0.5f});
    OK(w.picked().points.count(0) == 0);

    // a cor: só a face
    OK(h.key(Act::Mode, 3));
    if (!w.picked().empty()) h.key(Act::All);
    h.tapAt({0.5f, 0.2f, 0.f});
    if (w.picked().sides.empty()) h.tapAt({0.f, 0.2f, 0.5f});
    OK(w.picked().sides.size() == 1 && h.key(Act::Color) && h.key(Act::Swatch, 6));
    OK(w.bench().scene().paints.size() == 2 && h.key(Act::Slider, 0) && w.bench().scene().of(mesh(w).faces[static_cast<size_t>(*w.picked().sides.begin())].paint).metal == 50);
    shot(w, dir, "cor");
    OK(w.back() && w.back() && w.mode() == Mode::Whole && !w.back());

    // a segunda forma, espelhada, suave; a lista esconde e escolhe
    OK(h.key(Act::Add) && h.key(Act::Shape, 1) && h.key(Act::Twin) && w.bench().scene().things.size() == 3);
    OK(h.key(Act::Soft) && h.key(Act::Level, 2) && w.bench().scene().things[2].soft == 2);
    shot(w, dir, "suave");
    OK(h.key(Act::Mirror) && h.key(Act::Axis, 0) && w.bench().scene().things[2].mirror == 1);
    OK(h.key(Act::List));
    shot(w, dir, "lista");
    OK(h.key(Act::Eye, 0) && w.bench().scene().things[0].hidden && h.key(Act::Row, 1) && w.chosen().count(w.bench().scene().things[1].id));
    OK(w.back() && h.key(Act::Trash) && w.bench().scene().things.size() == 2 && w.chosen().empty());

    // a câmara: um dedo no vazio anda à volta; dois aproximam e o que está no meio deles não foge
    const maker::Eye e = w.eye();
    h.drag(W * 0.8f, H * 0.7f, 120, 0);
    OK(!near(w.eye().turn, e.turn) && w.eye().far == e.far);
    {
        const Lens l = w.lens();
        const Vec under = l.eye + l.ray(600, 300) * (l.far / dot(l.ray(600, 300), l.ahead));
        w.touch(app::Down, 0, 500, 300, h.t += 400); w.touch(app::Down, 1, 700, 300, h.t += 5);
        w.touch(app::Move, 0, 400, 340, h.t += 16); w.touch(app::Move, 1, 800, 340, h.t += 16);
        w.touch(app::Up, 0, 400, 340, h.t += 400); w.touch(app::Up, 1, 800, 340, h.t += 5);
        const auto q = h.at(under);
        OK(near(w.eye().far, l.far / 2, 0.01f) && near(q.first, 600, 1) && near(q.second, 340, 1));
    }
    OK(h.key(Act::Flat) && w.eye().flat && h.key(Act::Look, 2) && near(w.eye().turn, 0) && near(w.eye().tilt, 0) && h.key(Act::Fit));
    {   // sem perspetiva, o que está mais longe tem o mesmo tamanho
        const auto a = h.at({0, 0, 3}), b = h.at({1, 0, 3}), c = h.at({0, 0, -3}), d = h.at({1, 0, -3});
        const float n = b.first - a.first, f = d.first - c.first;
        OK(std::fabs(n - f) < n * 0.06f);
    }
    shot(w, dir, "direito");
    {   // cantos redondos: os degraus refazem-se sem perder a medida; e desistir deixa o cubo
        w.open({}, {});
        OK(h.key(Act::Add) && h.key(Act::Shape, 0) && h.key(Act::Mode, 2) && h.key(Act::All) && w.picked().lines.size() == 12);
        OK(h.key(Act::Bevel) && mesh(w).faces.size() == 26 && h.key(Act::Amount, 0, 0.5f));
        const float cut = solid::volume(mesh(w));
        OK(h.key(Act::More) && h.key(Act::More) && mesh(w).faces.size() == 6 + 12 * 4 + 8 * 12 && solid::closed(mesh(w)) && solid::volume(mesh(w)) > cut);
        shot(w, dir, "redondo");
        OK(h.key(Act::Less) && mesh(w).faces.size() == 6 + 12 * 2 + 8 * 3 && h.key(Act::Done) && w.panel() == Open::None);
        h.taps(2);
        OK(mesh(w).faces.size() == 6);
        // três cortes de uma vez, e dissolvê-los
        OK(h.key(Act::Mode, 0) && h.key(Act::Mode, 2));
        h.tapAt({0.5f, 0.45f, 0.5f});
        OK(w.picked().lines.size() == 1 && h.key(Act::Cut) && h.key(Act::More) && h.key(Act::More) && mesh(w).faces.size() == 18 && w.picked().lines.size() == 12);
        shot(w, dir, "cortes");
        OK(h.key(Act::Done) && w.picked().lines.size() == 12);
        shot(w, dir, "arestas");
        OK(h.key(Act::Melt) && mesh(w).faces.size() == 6 && mesh(w).at.size() == 8);
        // moldura em cima e em baixo, e uma ponte: um buraco de lado a lado
        OK(h.key(Act::Mode, 3) && h.key(Act::Many));
        h.tapAt({0, 1, 0});
        OK(w.picked().sides.size() == 1 && h.key(Act::Look, 4));
        h.tapAt({0.35f, 0, 0.35f});
        OK(w.picked().sides.size() == 2 && !h.key(Act::Unite));
        OK(h.key(Act::Bridge) && mesh(w).faces.size() == 6);  // de canto a canto não dá
        OK(h.key(Act::Inset) && h.key(Act::Amount, 0, 0.5f) && h.key(Act::Done) && h.key(Act::Bridge) && mesh(w).faces.size() == 4 + 8 + 4 && solid::closed(mesh(w)) && w.picked().sides.size() == 4);
        w.touch(app::Down, 0, 1300, 560, h.t += 400); w.touch(app::Move, 0, 1360, 420, h.t += 16); w.touch(app::Move, 0, 1400, 330, h.t += 16); w.touch(app::Up, 0, 1400, 330, h.t += 16);
        shot(w, dir, "ponte");
        // separar as faces do buraco, unir outra vez, pôr no chão e fixar o espelho
        const size_t all = mesh(w).faces.size();
        OK(h.key(Act::Apart) && w.mode() == Mode::Whole && w.bench().scene().things.size() == 2 && w.bench().scene().things[1].mesh->faces.size() == 4 && mesh(w).faces.size() == all - 4);
        OK(h.key(Act::List) && h.key(Act::Row, 0) && w.chosen().size() == 2 && w.back());
        shot(w, dir, "unir");
        OK(h.key(Act::Unite) && w.bench().scene().things.size() == 1 && mesh(w).faces.size() == all && w.chosen().size() == 1);
        const Vec c = w.bench().scene().things[0].place.at;
        OK(h.key(Act::Look, 2));
        const auto up = h.at(c + axisOf(1) * (w.lens().unit(c) * 74.f * density));
        OK(h.key(Act::Tool, 0));
        h.drag(up.first, up.second, 0, -90);
        OK(w.bench().scene().things[0].place.at.y > c.y + 0.1f && h.key(Act::Ground) && near(w.bench().scene().things[0].place.at.y, c.y, 0.001f));
        OK(!h.key(Act::Bake) && h.key(Act::Mirror) && h.key(Act::Axis, 0) && h.key(Act::Bake) && w.bench().scene().things[0].mirror == 0 && !h.key(Act::Bake));
    }
    {   // moldar: as ferramentas da peça inteira
        w.open({}, {});
        OK(h.key(Act::Add));
        for (int i = 0; i < kShapeCount; ++i) OK(w.wayTo(Act::Shape, i).box.w > 80);
        w.back();
        for (int i = 0; i < kShapeCount; ++i) OK(h.key(Act::Add) && h.key(Act::Shape, i) && w.bench().scene().things.size() == static_cast<size_t>(i) + 1 && solid::sound(*w.bench().scene().things.back().mesh));
        h.key(Act::Fit); shot(w, dir, "todas");
        w.open({}, {});
        OK(!h.key(Act::Chain) && h.key(Act::Add) && h.key(Act::Shape, 0) && h.key(Act::Forge) && w.panel() == Open::Forge);
        shot(w, dir, "moldar");
        OK(h.key(Act::Chain) && w.panel() == Open::Work && mesh(w).faces.size() == 18 && h.key(Act::More) && mesh(w).faces.size() == 24);
        const auto wide = [&](int axis) { return forge::room(mesh(w)).wide(axis); };
        OK(wide(0) > 3 && near(wide(1), 1) && h.key(Act::Way) && near(wide(0), 1));  // o eixo muda e a fila vai atrás
        shot(w, dir, "fila");
        OK(w.back() && mesh(w).faces.size() == 6);  // desistir deixa o cubo
        OK(h.key(Act::Around) && mesh(w).faces.size() == 48 && h.key(Act::Less) && mesh(w).faces.size() == 42);
        shot(w, dir, "roda");
        OK(h.key(Act::Done) && w.panel() == Open::None && mesh(w).faces.size() == 42);
        h.taps(2);
        OK(mesh(w).faces.size() == 6);  // é um passo só
        for (const Act a : {Act::Twist, Act::Curl, Act::Taper, Act::Shell, Act::Puff}) {
            OK(h.key(a) && w.panel() == Open::Work && solid::sound(mesh(w)) && solid::closed(mesh(w)));
            shot(w, dir, (std::string("molda") + std::to_string(static_cast<int>(a))).c_str());
            OK(h.key(Act::Amount, 0, 0.7f) && h.key(Act::Done) && w.panel() == Open::None && solid::closed(mesh(w)));
            h.taps(2);
            OK(mesh(w).faces.size() == 6);
        }
    }
    {   // animar: mexer marca, a agulha mostra, e a câmara do filme faz o mesmo
        w.open({}, {});
        OK(h.key(Act::Add) && h.key(Act::Shape, 0) && h.key(Act::Add) && h.key(Act::Shape, 1));
        OK(h.key(Act::Mode, 5) && w.filming() && w.mode() == Mode::Whole && !h.key(Act::Add));
        const auto thing = [&](size_t i) -> const Thing& { return w.bench().scene().things[i]; };
        const auto needle = [&](int f) { const ui::Box r = w.sheet().ruler(); h.tap(w.sheet().x(w.bench().scene(), static_cast<float>(f)), r.y + r.h * 0.5f); };
        const auto arrow = [&](int axis, float by) {
            const Vec c = thing(0).place.at;
            const float r = w.lens().unit(c) * 74.f * density;
            const auto p = h.at(c + axisOf(axis) * r), q = h.at(c + axisOf(axis) * (r + by));
            h.drag(p.first, p.second, q.first - p.first, q.second - p.second);
        };
        OK(h.key(Act::Label, 2) && w.chosen().count(thing(0).id));  // o cubo é o mais antigo: a última linha
        const float x0 = thing(0).place.at.x;
        needle(48);
        OK(w.sheet().now == 48);
        arrow(0, 2.f);
        OK(thing(0).keys.size() == 2 && thing(0).keys[0].at == 0 && thing(0).keys[1].at == 48 && near(thing(0).place.at.x, x0 + 2.f, 0.1f) && thing(1).keys.empty());
        needle(0);
        OK(near(thing(0).place.at.x, x0));
        needle(24);
        OK(near(thing(0).place.at.x, x0 + 1.f, 0.1f) && thing(0).keys.size() == 2);
        shot(w, dir, "animar");
        // desfazer deixa a agulha onde está, e o objeto onde lhe toca
        h.taps(2);
        OK(thing(0).keys.empty() && near(thing(0).place.at.x, x0) && w.sheet().now == 24);
        h.taps(3);
        OK(thing(0).keys.size() == 2 && near(thing(0).place.at.x, x0 + 1.f, 0.1f));
        // rodar mais do que uma volta fica com as voltas
        needle(48);
        OK(h.key(Act::Tool, 1) && h.key(Act::Look, 1));
        {
            const Vec c = thing(0).place.at;
            const float r = w.lens().unit(c) * 74.f * density, a0 = 0.3f, full = 6.2831853f * 1.25f;
            const auto on = [&](float a) { return h.at(c + Vec{std::sin(a), 0, std::cos(a)} * r); };
            auto p = on(a0);
            w.touch(app::Down, 0, p.first, p.second, h.t += 400);
            for (int i = 1; i <= 60; ++i) { p = on(a0 + full * static_cast<float>(i) / 60.f); w.touch(app::Move, 0, p.first, p.second, h.t += 16); }
            w.touch(app::Up, 0, p.first, p.second, h.t += 16);
            OK(thing(0).keys[1].rounds == 1);
            needle(24);
            OK(near(std::fabs(key3d::angle(world::Turn{}, thing(0).place.turn, {0, 1, 0})), 6.2831853f * 0.375f, 0.1f));
        }
        OK(h.key(Act::Tool, 0) && h.key(Act::Look, 2));
        // o ritmo, marcar e tirar, saltar de um para outro
        OK(h.key(Act::Ease) && w.panel() == Open::Ease);
        shot(w, dir, "ritmo3d");
        OK(h.key(Act::Rhythm, motion::Cut) && thing(0).keys[0].ease == motion::Cut && near(thing(0).place.at.x, x0) && h.key(Act::Rhythm, motion::Linear) && w.back());
        OK(h.key(Act::Mark) && thing(0).keys.size() == 3 && thing(0).keys[1].at == 24 && h.key(Act::Next) && w.sheet().now == 48 && h.key(Act::Prev) && w.sheet().now == 24 && h.key(Act::Mark) && thing(0).keys.size() == 2);
        // copiar a pose do princípio para o fim: volta a casa
        needle(0);
        OK(h.key(Act::Copy));
        needle(96);
        OK(h.key(Act::Paste) && thing(0).keys.size() == 3 && thing(0).keys[2].at == 96 && near(thing(0).place.at.x, x0));
        // arrastar um keyframe na folha
        {
            const float y = w.sheet().top(2) + ui::dope::Sheet::kRow * density * 0.5f, from = w.sheet().x(w.bench().scene(), 48), to = w.sheet().x(w.bench().scene(), 60);
            h.drag(from, y, to - from, 0);
            OK(thing(0).keys.size() == 3 && thing(0).keys[1].at == 60 && w.sheet().now == 60);
            h.taps(2);
            OK(thing(0).keys[1].at == 48);
        }
        // reproduzir: anda ao ritmo da cena e volta ao princípio; mexer na régua para
        needle(0);
        OK(h.key(Act::Play) && w.playing());
        h.t += 1000;
        OK(w.tick(h.t) && w.sheet().now == 24 && !w.tick(h.t + 1));
        w.tick(h.t += 4100);
        OK(w.sheet().now == 122 - 121 && w.playing());
        needle(10);
        OK(!w.playing() && w.sheet().now == 10);
        // fora da animação, mexer leva-a toda
        OK(h.key(Act::Mode, 0) && !w.filming());
        {
            const Vec was0 = thing(0).keys[0].place.at, was2 = thing(0).keys[1].place.at;
            arrow(1, 1.f);
            const Vec d0 = thing(0).keys[0].place.at - was0, d2 = thing(0).keys[1].place.at - was2;
            OK(thing(0).keys.size() == 3 && near(d0.y, 1, 0.05f) && near(d2.y, 1, 0.05f) && near(d0.x, 0));
        }
        // a câmara: ver por ela, andar à volta noutro frame, e ela vai de um sítio ao outro
        OK(h.key(Act::Mode, 5));
        needle(0);
        const float free = w.eye().turn;
        OK(h.key(Act::Film) && w.through());
        needle(72);
        h.drag(300, 380, 240, 0);
        OK(w.bench().scene().sights.size() == 2 && w.bench().scene().sights[1].at == 72);
        const float there = w.eye().turn;
        shot(w, dir, "camara3d");
        needle(36);
        OK(near(w.eye().turn, free + (there - free) * 0.5f, 0.05f));
        OK(h.key(Act::Film) && !w.through() && near(w.eye().turn, free) && h.key(Act::Fit));
        shot(w, dir, "camara_fora");
        // a duração e a cadência
        OK(h.key(Act::Time) && h.key(Act::Longer) && w.bench().scene().length == 132 && h.key(Act::Shorter) && w.bench().scene().length == 120);
        shot(w, dir, "duracao3d");
        for (int i = 0; i < 9; ++i) OK(h.key(Act::Shorter));
        OK(w.bench().scene().length == 96);  // não corta o que está marcado
        OK(h.key(Act::Rate, 0) && w.bench().scene().fps == 12 && thing(0).keys[2].at == 48 && w.bench().scene().length == 48 && w.back());
        // dois dedos aproximam a folha
        {
            const ui::Box r = w.sheet().rows();
            const float cell = w.sheet().cell(w.bench().scene());
            w.touch(app::Down, 0, 700, r.y + 20, h.t += 400); w.touch(app::Down, 1, 900, r.y + 20, h.t += 5);
            w.touch(app::Move, 0, 600, r.y + 20, h.t += 16); w.touch(app::Move, 1, 1000, r.y + 20, h.t += 16);
            w.touch(app::Up, 0, 600, r.y + 20, h.t += 16); w.touch(app::Up, 1, 1000, r.y + 20, h.t += 5);
            OK(w.sheet().cell(w.bench().scene()) > cell * 1.5f);
        }
        // prender: o ponto de apoio em baixo, e a esfera vai com o cubo
        {
            w.open({}, {});
            OK(h.key(Act::Add) && h.key(Act::Shape, 0) && h.key(Act::Add) && h.key(Act::Shape, 1) && h.key(Act::Look, 2));
            const Vec ball = thing(1).place.at;
            OK(w.chosen().count(thing(1).id) && !h.key(Act::Free) && h.key(Act::Hook) && w.hooking() && w.back() && !w.hooking() && h.key(Act::Hook));
            shot(w, dir, "prender");
            h.tapAt(thing(0).place.at + Vec{-0.3f, 0.3f, 0.5f});
            OK(!w.hooking() && thing(1).parent == thing(0).id && solid::length(thing(1).place.at - ball) < 1e-4f && w.chosen().count(thing(1).id));
            // o contrário não pode ser
            h.tapAt(thing(0).place.at + Vec{-0.3f, 0.3f, 0.5f});
            OK(w.chosen().count(thing(0).id) && h.key(Act::Hook));
            h.tapAt(ball);
            OK(thing(0).parent == 0);
            // o pivô: em baixo, sem o cubo sair do sítio
            OK(h.key(Act::Pivot) && w.panel() == Open::Pivot && h.key(Act::Stand, 2) && near(thing(0).place.at.y, 0) && near(mesh(w).at[0].y + thing(0).place.at.y, 0));
            shot(w, dir, "pivo");
            const float rise = thing(0).place.at.y;
            arrow(1, 1.f);
            OK(w.panel() == Open::Pivot && near(thing(0).place.at.y, rise + 1.f, 0.05f) && near(mesh(w).at[0].y + thing(0).place.at.y, 0) && solid::length(thing(1).place.at - ball) < 1e-3f);
            OK(h.key(Act::Stand, 0) && h.key(Act::Kin) && w.panel() == Open::None);
            arrow(1, 1.f);
            OK(near(thing(1).place.at.y, ball.y + 1.f, 0.05f) && near(thing(1).place.at.x, ball.x));
            shot(w, dir, "preso");
            // a animar o cubo, a esfera acompanha sem ter keyframes; e a cópia dos dois prende-se à cópia
            OK(h.key(Act::Mode, 5));
            needle(40);
            OK(h.key(Act::Fit));
            arrow(0, -0.8f);
            OK(thing(1).keys.empty() && near(thing(1).place.at.x, ball.x - 0.8f, 0.1f));
            needle(0);
            OK(near(thing(1).place.at.x, ball.x) && h.key(Act::Mode, 0) && h.key(Act::Many) && h.key(Act::List) && h.key(Act::Row, 1) && w.chosen().size() == 2 && w.back() && h.key(Act::Twin));
            OK(w.bench().scene().things.size() == 4 && thing(3).parent == thing(2).id && near(thing(3).place.at.x, ball.x + 0.2f));
            OK(h.key(Act::Many) && h.key(Act::List) && h.key(Act::Row, 1) && h.key(Act::Free) && thing(1).parent == 0 && near(thing(1).place.at.x, ball.x));
            OK(h.key(Act::Mode, 5));
        }
        // apagar o objeto apaga a linha; e desfazer com a agulha para lá do fim não rebenta
        OK(h.key(Act::Mode, 0) && h.key(Act::Trash) && w.bench().scene().things.size() == 3);
        for (int i = 0; i < 40; ++i) { h.taps(2); w.sight(); }
        for (int i = 0; i < 40; ++i) { h.taps(3); w.sight(); }
        w.open({}, {});
    }
    {   // uma imagem da galeria numa peça
        struct Phone : media::Source {
            bool ok = true, asked = false, device = true, waiting = false;
            std::vector<uint8_t> file;
            std::shared_ptr<std::vector<media::Entry>> all = std::make_shared<std::vector<media::Entry>>();
            std::vector<media::Entry> picks;
            bool allowed() override { return ok; }
            void ask() override { asked = true; }
            void browse() override {}
            bool pick(bool image) override { waiting = device && image; return waiting; }
            Choice picked(std::vector<media::Entry>* out) override { if (waiting) return Choice::Waiting; *out = picks; return Choice::Made; }
            void refresh() override {}
            media::List list() override { return all; }
            std::shared_ptr<const media::Thumb> thumb(int64_t) override { return nullptr; }
            bool news() override { return false; }
            bool read(int64_t id, std::vector<uint8_t>* out) override { *out = id == 7 ? file : std::vector<uint8_t>{1, 2, 3}; return true; }
            std::shared_ptr<media::Reel> video(const media::Entry&) override { return nullptr; }
        } phone;
        for (int i = 0; i < 12; ++i) phone.all->push_back({i, "foto.jpg", 0, -1});
        { std::vector<uint8_t> px(80 * 40 * 4, 255); for (size_t i = 0; i < px.size(); i += 4) px[i] = static_cast<uint8_t>(i / 4 % 80 * 3); stills::Png p; phone.file = p.encode(px.data(), 80, 40, false); }
        const auto wait = [&] { for (int i = 0; i < 400; ++i) { w.tick(h.t += 16); if (!w.waiting()) return; std::this_thread::sleep_for(std::chrono::milliseconds(2)); } };
        const auto print = [&] { return w.bench().scene().of(mesh(w).faces[0].paint).print; };
        w.open({}, {});
        OK(h.key(Act::Add) && h.key(Act::Shape, 0) && h.key(Act::Tab, 2) && w.panel() == Open::Art && h.key(Act::Fetch) && w.panel() == Open::Art);  // sem galeria só diz porquê
        w.photos = &phone;
        w.back(); h.key(Act::Tab, 2);
        OK(h.key(Act::Fetch) && phone.waiting && w.waiting());
        w.tick(h.t += 16);
        phone.waiting = false; phone.picks = {{7, "foto.png", 0, -1}};
        wait();
        OK(print().art && print().art->image.w == 80 && w.panel() == Open::Art);
        shot(w, dir, "imagem");
        const size_t faces = mesh(w).faces.size();
        for (int i = 0; i < print::kWays; ++i) OK(h.key(Act::Cast, i) && print().way == i);
        for (int i = 0; i < print::kEdges; ++i) OK(h.key(Act::Rim, i) && print().edge == i);
        for (int i = 0; i < 5; ++i) { const auto was = print(); OK(h.key(Act::Knob, i, 0.8f) && print() != was && w.wayTo(Act::Knob, i).box.w > 80); }
        OK(h.key(Act::Knob, 1, 0.5f) && print().turn == 0 && mesh(w).faces.size() == faces);
        h.taps(2);
        OK(print().turn != 0);  // cada arrasto é um passo
        const auto art = print().art;
        OK(h.key(Act::Bare) && !print().art && h.key(Act::Art, 0) && print().art == art && print().size == 50);  // continua à mão, sem ir outra vez à galeria
        OK(h.key(Act::Tab, 1)); shot(w, dir, "materiais");
        OK(h.key(Act::Fabric, fabric::Lava) && !print().art && h.key(Act::Tab, 2));
        // um ficheiro que não é imagem, e desistir de escolher, não mudam nada
        const auto rev = w.bench().revision();
        OK(h.key(Act::Fetch)); phone.waiting = false; phone.picks = {{9, "x", 0, -1}}; wait();
        OK(h.key(Act::Fetch)); phone.waiting = false; phone.picks.clear(); wait();
        OK(w.bench().revision() == rev && !print().art);
        // num telemóvel sem galeria própria, há um painel
        phone.device = false;
        OK(h.key(Act::Fetch) && w.panel() == Open::Photos);
        shot(w, dir, "galeria");
        OK(h.key(Act::Photo, 7)); wait();
        OK(w.panel() == Open::Art && print().art && print().art != art);
        phone.ok = false;
        OK(h.key(Act::Fetch) && phone.asked && w.panel() == Open::Photos && w.back() && w.panel() == Open::None);
        // a esculpir continua a ver-se a cor dela
        OK(h.key(Act::Mode, 4)); wait();
        w.sight();
        OK(w.back());
        w.photos = nullptr;
    }
    OK(h.key(Act::Back) && w.takeLeaving() && !w.takeLeaving());
    // um gesto que o sistema corta não deixa nada a meio
    w.touch(app::Down, 0, 800, 300, h.t += 400); w.touch(app::Cancel, 0, 0, 0, h.t += 5);
    OK(!w.busy());
    std::printf("studio_workshop_test OK\n");
}
