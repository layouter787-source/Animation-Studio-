// Esculpir no ecrã, com os dedos de quem usa a app: entrar, cada pincel, a simetria, a máscara, o detalhe, desfazer, os dois dedos e sair.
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
    bool key(Act a, int i = 0) {
        for (int n = 0; n < 4; ++n) {
            const auto z = w.wayTo(a, i);
            if (z.box.w <= 0) return false;
            tap(z.box.x + z.box.w * 0.5f, z.box.y + z.box.h * 0.5f);
            if (z.act == a && z.i == i) return true;
        }
        return false;
    }
    void drag(float x, float y, float dx, float dy, int n = 12) {
        w.touch(app::Down, 0, x, y, t += 400);
        for (int i = 1; i <= n; ++i) w.touch(app::Move, 0, x + dx * static_cast<float>(i) / static_cast<float>(n), y + dy * static_cast<float>(i) / static_cast<float>(n), t += 16);
        w.touch(app::Up, 0, x + dx, y + dy, t += 16);
    }
    /** Espera pelo que se está a preparar noutro fio. */
    bool ready() { for (int i = 0; i < 4000 && w.sculptor().busy(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); w.tick(t += 5); } w.tick(t += 5); return w.sculptor().ready() && !w.sculptor().busy(); }
};
const Thing& it(const Workshop& w) { return w.bench().scene().things[0]; }
float bulk(const Workshop& w) { return solid::volume(*it(w).mesh); }
}  // namespace

int main() {
    float density = 2.f;
    font::Font font;
    Workshop w(density, font);
    w.layout(W, H);
    w.open({}, {});
    Hand h{w};
    // sem nada escolhido não se entra
    OK(h.key(Act::Mode, 4) && w.mode() == Mode::Whole);
    OK(h.key(Act::Add) && h.key(Act::Shape, 1) && it(w).mesh->faces.size() < 1000);
    const auto simple = it(w).mesh;
    OK(h.key(Act::Mode, 4) && w.mode() == Mode::Sculpt && h.ready());
    OK(it(w).mesh->faces.size() > 15000 && it(w).round && solid::closed(*it(w).mesh));  // ficou com pontos que cheguem
    const float x = W * 0.5f, y = H * 0.5f, full = bulk(w);
    // cada pincel muda a peça num passo só, e desfazer volta ao que era
    for (int b = 0; b < sculpt::kBrushes; ++b) {
        OK(h.key(Act::Brush, b) && static_cast<int>(w.sculptor().tip.brush) == b);
        const auto was = it(w).mesh;
        const auto old = it(w).mask;
        h.drag(x - 90, y, 160, 30);
        OK(!w.busy());
        if (b == static_cast<int>(sculpt::Brush::Mask)) OK(it(w).mesh == was && it(w).mask && it(w).mask->size() == was->at.size());
        else OK(it(w).mesh != was && it(w).mesh->faces.same(was->faces));
        for (const Vec& p : it(w).mesh->at) OK(std::isfinite(p.x + p.y + p.z));
        OK(h.key(Act::Undo) && it(w).mesh == was && it(w).mask == old);
        w.tick(h.t += 16);
        const std::vector<Vec> now = w.sculptor().clay()->out();  // o que se vê também voltou
        for (size_t i = 0; i < now.size(); ++i) OK(solid::length(now[i] - was->at[i]) < 1e-5f);
    }
    // pôr e tirar
    OK(h.key(Act::Brush, 0));
    h.drag(x - 90, y, 160, 0);
    OK(bulk(w) > full * 1.001f && h.key(Act::Undo));
    w.tick(h.t += 16);
    OK(h.key(Act::Invert) && w.sculptor().tip.invert);
    h.drag(x - 90, y, 160, 0);
    OK(bulk(w) < full * 0.999f && h.key(Act::Undo) && h.key(Act::Invert));
    w.tick(h.t += 16);
    // um toque só também deixa marca; fora da peça anda-se à volta
    { const auto was = it(w).mesh; h.tap(x, y); OK(it(w).mesh != was && h.key(Act::Undo)); w.tick(h.t += 16); }
    { const auto was = it(w).mesh; const float turn = w.eye().turn; h.drag(300, 400, 90, 0); OK(it(w).mesh == was && w.eye().turn != turn); }
    // dois dedos a chegar quase juntos: a vista mexe, a peça não, e não fica nenhum passo
    {
        const auto was = it(w).mesh;
        const float far = w.eye().far;
        w.touch(app::Down, 0, x - 60, y, h.t += 400); w.touch(app::Move, 0, x - 45, y, h.t += 16); w.touch(app::Move, 0, x - 30, y, h.t += 16);
        w.touch(app::Down, 1, x + 80, y, h.t += 16);
        w.touch(app::Move, 0, x - 150, y, h.t += 16); w.touch(app::Move, 1, x + 200, y, h.t += 16);
        w.touch(app::Up, 0, x - 150, y, h.t += 300); w.touch(app::Up, 1, x + 200, y, h.t += 5);
        OK(it(w).mesh == was && w.eye().far < far && !w.busy());
        const std::vector<Vec> now = w.sculptor().clay()->out();
        for (size_t i = 0; i < now.size(); ++i) OK(solid::length(now[i] - was->at[i]) < 1e-5f);
        OK(h.key(Act::Fit));
    }
    // o sistema corta o gesto: volta tudo atrás
    { const auto was = it(w).mesh; w.touch(app::Down, 0, x, y, h.t += 400); w.touch(app::Move, 0, x + 60, y, h.t += 16); w.touch(app::Cancel, 0, 0, 0, h.t += 5); OK(it(w).mesh == was && !w.busy()); }
    // os cursores
    {
        const float force = w.sculptor().tip.force;
        const auto slide = [&](Act a, float from, float to) { for (const auto& z : w.zones()) if (z.act == a) { h.drag(z.box.x + z.box.w * 0.5f, z.box.y + z.box.h * from, 0, z.box.h * (to - from)); return true; } return false; };
        OK(slide(Act::Force, 0.5f, 0.1f) && w.sculptor().tip.force > force && w.sculptor().tip.force > 0.95f);
        OK(slide(Act::Wide, 0.5f, 0.3f));
        h.drag(x, y, 40, 0);
        OK(w.sculptor().tip.radius > 0.1f && h.key(Act::Undo));
        w.tick(h.t += 16);
    }
    // a simetria faz os dois lados
    OK(h.key(Act::Look, 2) && h.key(Act::Even) && w.panel() == Open::Even && h.key(Act::Side, 0) && w.sculptor().tip.mirror == 1);
    OK(h.key(Act::Brush, 1) && w.panel() == Open::None);
    h.drag(x + 90, y - 40, 0, 90);
    {
        double l = 0, r = 0;
        const Mesh& m = *it(w).mesh;
        for (const Vec& p : m.at) { const double k = std::max(0.f, solid::length(p) - 0.5f); if (p.x < 0) l += k; else r += k; }
        OK(l > 0.5 && std::fabs(l - r) < 0.06 * (l + r));
    }
    // a máscara: protege, troca-se e limpa-se
    OK(h.key(Act::Brush, 9) && w.panel() == Open::Mask && h.key(Act::Remask) && it(w).mask && (*it(w).mask)[0] == 255);
    { const auto was = it(w).mesh; OK(h.key(Act::Brush, 1)); h.drag(x - 60, y, 100, 0); for (size_t i = 0; i < was->at.size(); ++i) OK(solid::length(was->at[i] - it(w).mesh->at[i]) < 1e-6f); }
    OK(h.key(Act::Brush, 9) && h.key(Act::Unmask) && !it(w).mask);
    // o detalhe: refazer com menos e com mais, e dividir
    OK(h.key(Act::Detail) && w.panel() == Open::Detail);
    { const size_t was = it(w).mesh->faces.size(); OK(h.key(Act::Split) && h.ready() && it(w).mesh->faces.size() == was * 4 && w.sculptor().clay()->points() == it(w).mesh->at.size()); }
    { for (const auto& z : w.zones()) if (z.act == Act::Many2) { h.tap(z.box.x + z.box.w * 0.4f, z.box.y + z.box.h * 0.5f); break; } OK(h.key(Act::Remake) && h.ready()); const size_t n = it(w).mesh->faces.size(); OK(n > 5000 && n < 25000 && solid::sound(*it(w).mesh)); }
    // guardar e ler: a peça e a máscara voltam iguais
    {
        OK(h.key(Act::Brush, 9));
        h.drag(x - 60, y, 100, 0);
        maker::Scene s;
        maker::Eye e;
        OK(it(w).mask && maker::decode(maker::encode(w.bench().scene(), w.eye()), &s, &e) && s.things.size() == 1 && s.things[0].mask && *s.things[0].mask == *it(w).mask && s.things[0].mesh->at.size() == it(w).mesh->at.size());
    }
    OK(w.portrait(64, 36)().size() == 64 * 36 * 4);
    // desfazer tudo: volta-se à esfera simples, e sai-se da escultura
    for (int i = 0; i < 40 && w.bench().canUndo() && it(w).mesh != simple; ++i) { OK(h.key(Act::Undo)); h.ready(); }
    OK(it(w).mesh == simple && w.mode() == Mode::Whole && !w.sculptor().on());
    // entrar e sair logo não estraga nada; e uma peça com espelho entra já com a simetria
    OK(h.key(Act::Mode, 4) && w.back() && w.mode() == Mode::Whole);
    for (int i = 0; i < 400; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); w.tick(h.t += 5); if (!w.sculptor().busy()) break; }
    OK(it(w).mesh == simple);
    // um plano não tem dentro: partem-se as faces dele
    OK(h.key(Act::Add) && h.key(Act::Shape, 5) && h.key(Act::Mode, 4) && h.ready());
    OK(w.bench().scene().things[1].mesh->faces.size() > 10000);
    w.close();
    std::printf("studio_carve_test OK\n");
}
