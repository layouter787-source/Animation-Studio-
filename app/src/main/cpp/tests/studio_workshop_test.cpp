// O ecrã de modelar em 3D, com os dedos de quem usa a app: pôr formas, escolher, mexer nas pegas, as ferramentas, desfazer e a câmara.
// Com [letra] [pasta], guarda imagens do ecrã sem placa gráfica.
#include <cstdio>
#include <string>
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
    bool key(Act a, int i = 0, float k = 0.5f) { for (const auto& z : w.zones()) if (z.act == a && z.i == i) { tap(z.box.x + z.box.w * k, z.box.y + z.box.h * 0.5f); return true; } return false; }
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
    OK(h.key(Act::Back) && w.takeLeaving() && !w.takeLeaving());
    // um gesto que o sistema corta não deixa nada a meio
    w.touch(app::Down, 0, 800, 300, h.t += 400); w.touch(app::Cancel, 0, 0, 0, h.t += 5);
    OK(!w.busy());
    std::printf("studio_workshop_test OK\n");
}
