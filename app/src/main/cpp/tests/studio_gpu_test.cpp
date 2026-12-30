// Desenho na GPU comparado com a CPU, com OpenGL ES 3 por programa (Mesa, sem ecrã). Não está na lista do CI (testNativeCpp) porque
// precisa das bibliotecas: apt-get install libegl-dev libgles-dev libegl-mesa0 libgl1-mesa-dri. A partir de app/src/main/cpp:
//   g++ -std=c++17 -O1 -Wall -Wextra -pthread -I. -Itests tests/studio_gpu_test.cpp -lEGL -lGLESv2 -o /tmp/t && EGL_PLATFORM=surfaceless /tmp/t
#include <thread>
#include <cstring>
#include <fstream>
#include <EGL/egl.h>

#include <chrono>
#include <cstdio>
#include <functional>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include "fake_clip.hpp"
#include "world_case.hpp"
#include "studio_cover.hpp"
#include "studio_gpu.hpp"
#include "studio_reel.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

using Image = std::vector<uint8_t>;

struct Target {
    GLuint fbo = 0, tex = 0;
    int w, h;
    Target(int W, int H) : w(W), h(H) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    }
    Image shot(gpu::Renderer& r, app::Session& s) {
        r.draw(s, fbo, false);
        Image px(static_cast<size_t>(w) * h * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        return px;
    }
};

struct Diff { double mean = 0; int worst = 0; double far = 0; };
/** Diferença nos píxeis onde há tinta numa das duas; [far]: fração deles que se afasta mais de 24 níveis. */
static Diff compare(const Image& a, const Image& b) {
    Diff d;
    size_t n = 0, far = 0;
    for (size_t i = 0; i < a.size(); i += 4) {
        if (a[i] > 250 && b[i] > 250) continue;
        const int k = std::abs(a[i] - b[i]);
        d.mean += k; d.worst = std::max(d.worst, k); far += k > 24; ++n;
    }
    if (n) { d.mean /= n; d.far = static_cast<double>(far) / n; }
    return d;
}

/** Média de blocos de 6 x 6: o tom, sem o grão fino. */
static Image averaged(const Image& a, int w, int h) {
    Image o(a.size(), 255);
    for (int y = 0; y + 6 <= h; y += 6)
        for (int x = 0; x + 6 <= w; x += 6) {
            int sum = 0;
            for (int k = 0; k < 36; ++k) sum += a[(static_cast<size_t>(y + k / 6) * w + x + k % 6) * 4];
            for (int k = 0; k < 36; ++k) o[(static_cast<size_t>(y + k / 6) * w + x + k % 6) * 4] = static_cast<uint8_t>(sum / 36);
        }
    return o;
}

static void swipe(app::Session& s, float x0, float y0, float x1, float y1, int64_t& t, bool lift = true) {
    s.pointer(app::Down, 1, x0, y0, 0.7f, t);
    for (int i = 1; i <= 24; ++i) {
        t += 8;
        s.pointer(app::Move, 1, x0 + (x1 - x0) * i / 24, y0 + (y1 - y0) * i / 24 + 14.f * std::sin(i * 0.5f), 0.7f, t);
    }
    if (lift) { t += 8; s.pointer(app::Up, 1, x1, y1 + 14.f * std::sin(12.f), 0.7f, t); }
}

/** Uma afinação que mexe em tudo o que o pincel deixa mexer. */
static tune::Ref strong(const library::Brush& b) {
    const brushspec::Knobs k = brushspec::knobsOf(b.preset.id, b.preset.taper, b.preset.hardness);
    if (!k.can) return nullptr;
    tune::Tune t = k.natural;
    t.set(tune::Tapered, 1); t.set(tune::In, 0.1f); t.set(tune::Out, 0.3f); t.set(tune::InLength, 2); t.set(tune::OutAlpha, 0.4f);
    t.set(tune::FastThin, 0.5f); t.set(tune::PressWide, 0.6f); t.set(tune::PressDark, 0.5f); t.set(tune::Shake, 0.3f); t.set(tune::SizeVary, 0.3f);
    t.set(tune::Edge, 0.6f); t.set(tune::Paper, 0.3f); t.set(tune::Round, 0.4f); t.set(tune::Angle, 30); t.set(tune::AngleVary, 0.2f);
    return std::make_shared<tune::Tune>(t);
}

int main(int argc, char** argv) {
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint n = 0;
    EGLConfig cfg{};
    const EGLint want[] = {EGL_RENDERABLE_TYPE, 0x0040, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
    const EGLint es3[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    if (!eglInitialize(dpy, nullptr, nullptr) || !eglChooseConfig(dpy, want, &cfg, 1, &n) || n < 1) { std::printf("sem EGL\n"); return 2; }
    const EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, es3);
    if (!eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) { std::printf("sem contexto\n"); return 2; }

    constexpr int W = 480, H = 320;
    gpu::Renderer R;
    const bool ready = R.init(gpu::Msaa{});
    CHECK(ready);
    if (!ready) return 1;
    std::printf("%s, %dx\n", reinterpret_cast<const char*>(glGetString(GL_RENDERER)), R.samples());
    Target out(W, H);

    int file = 0;
    auto open = [&](app::Session& s, bool gpu) {
        const std::string path = "/tmp/studio_gpu_" + std::to_string(::getpid()) + "_" + std::to_string(file++) + ".anp";
        CHECK(s.create(path, W, H, 12));
        s.setGpu(gpu);
        s.setViewport(W, H);
        s.setView(Xform{});
        s.onion = false;
        s.tool = app::Tool::Pen;
        ::unlink(path.c_str());
    };

    // ---- um traço de cada motor: a GPU dá o mesmo que a CPU à escala da folha, e o traço em curso é o que fica ----
    struct Case { const char* brush; float width, hardness; double mean, far; };
    const Case cases[] = {
        {"luz.neon", 40.f, 0.f, 6, 0.03}, {"luz.raio-ramos", 60.f, 0.f, 6, 0.03}, {"lapis.6b", 30.f, 0.6f, 6, 0.03}, {"aquarela.redondo", 40.f, 0.7f, 6, 0.03}, {"ceu.nuvens", 90.f, 0.72f, 6, 0.03},
        {"pencil_hb", 5.f, 1.f, 8, 0.05},  {"pencil_6b", 30.f, 1.f, 6, 0.03}, {"airbrush", 60.f, 0.f, 4, 0.01}, {"oil", 50.f, 1.f, 6, 0.03},
        {"crayon", 40.f, 1.f, 8, 0.05},    {"pastel", 40.f, 0.5f, 6, 0.03},   {"charcoal", 30.f, 1.f, 5, 0.03}, {"caneta-b", 20.f, 0.4f, 5, 0.03},
        {"natureza.pinho", 90.f, 1.f, 6, 0.05}, {"natureza.grama", 70.f, 1.f, 6, 0.05}, {"natureza.seca", 120.f, 1.f, 6, 0.05}, {"luz.fogo", 90.f, 0.f, 6, 0.03}, {"luz.fogo-anime", 90.f, 0.f, 8, 0.05},
        {"ceu.lua-real", 150, 1.f, 6, 1.f}, {"ceu.nevoa-fios", 120, 1.f, 6, 0.03f},
        {"p_foliage", 60.f, 1.f, 3, 0.01},
    };
    for (const Case& k : cases) {
        app::Session g, c;
        Image shots[2];
        for (app::Session* s : {&g, &c}) {
            open(*s, s == &g);
            s->brush = k.brush; s->width = k.width; s->hardness = k.hardness; s->color = 0xFF000000u;
            int64_t t = 1000;
            swipe(*s, 70, 120, 400, 200, t);
            s->render();
        }
        shots[0] = out.shot(R, g);
        shots[1] = c.screen();
        // um lápis fino a CPU calcula-o a 1,25x e reduz (sai desfocado): aí compara-se o tom, não cada grão
        const bool thin = std::string(k.brush).rfind("natureza.", 0) == 0;  // fios mais finos do que um píxel: 4 amostras contra 64, compara-se também o tom
        const bool fine = thin || (k.width < 24.f && std::string(k.brush).rfind("pencil", 0) == 0);
        const Diff d = fine ? compare(averaged(shots[0], W, H), averaged(shots[1], W, H)) : compare(shots[0], shots[1]);
        std::printf("%-10s média %.1f  pior %d  longe %.1f%%  (pincel %d, liso %d, CPU %d)\n", k.brush, d.mean, d.worst, d.far * 100, R.stats.textured, R.stats.flat, R.stats.cpu);
        CHECK(d.mean < k.mean && d.far < k.far);
        CHECK((R.stats.cpu > 0) == (std::string(k.brush) == "p_foliage"));

        // andar com a vista: a mesma imagem, deslocada (o papel vai com a folha)
        g.setView(Xform{1.f, 0.f, 13.f, -9.f});
        g.render();
        const Image moved = out.shot(R, g);
        int worst = 0, off = 0;
        const int slack = std::string(k.brush).rfind("luz.", 0) == 0 ? 16 : 2;  // a luz amplifica 15 vezes a última casa da cobertura na beira do miolo
        for (int y = 40; y < H - 40; ++y)
            for (int x = 40; x < W - 40; ++x)
            {
                const int e = std::abs(shots[0][(static_cast<size_t>(y) * W + x) * 4] - moved[(static_cast<size_t>(y - 9) * W + x + 13) * 4]);
                worst = std::max(worst, e);
                off += e > slack;
            }
        // nos fios mais finos do que um píxel, uma amostra mesmo em cima da borda pode cair para o outro lado: só essa, e em poucos píxeis
        if (R.stats.cpu == 0) CHECK(thin ? worst <= 64 && off <= 8 : off == 0);
        if (worst > 2) std::printf("   andar com a vista: pior %d, %d píxeis\n", worst, off);
    }
    {  // ao vivo = largado, com zoom e rotação (pincel sem ponta final)
        for (const char* brush : {"airbrush", "oil"}) {
            app::Session s;
            open(s, true);
            s.setView(Xform{2.3f, 0.4f, -60.f, -120.f});
            s.brush = brush; s.width = 24.f; s.stabilizer = 0.f; s.smoothing = 0.f; s.taper = 0.f;
            int64_t t = 1000;
            swipe(s, 90, 100, 380, 210, t, false);
            s.pointer(app::Move, 1, 380, 210 + 14.f * std::sin(12.f), 0.7f, t += 8);
            s.render();
            const Image live = out.shot(R, s);
            s.pointer(app::Up, 1, 380, 210 + 14.f * std::sin(12.f), 0.7f, t += 8);
            s.render();
            const Diff d = compare(live, out.shot(R, s));
            std::printf("ao vivo/largado %-9s média %.2f  pior %d\n", brush, d.mean, d.worst);
            CHECK(d.worst <= 2);
        }
    }
    {  // pintar o traço em curso aos poucos, imagem a imagem, dá o mesmo que pintá-lo todo de uma vez
        gpu::Renderer whole;
        CHECK(whole.init(gpu::Msaa{}));
        int most = 0;
        for (const library::Brush& b : library::kBrushes) {
            app::Session s;
            open(s, true);
            s.setView(Xform{1.3f, 0.2f, -20.f, -50.f});
            int64_t t = 1000;
            const bool under = (most++ & 1) != 0;  // metade com um desenho já por baixo
            s.brush = "caneta-b"; s.width = 9.f;
            if (under) swipe(s, 40, 60, 420, 250, t);
            s.brush = b.preset.id; s.width = std::min(40.f, b.preset.size); s.taper = b.preset.taper; s.hardness = b.preset.hardness;
            if (most % 3 == 0) s.penTune = strong(b);
            s.pointer(app::Down, 1, 70, 90, 0.7f, t += 8);
            Image bit;
            for (int i = 1; i <= 36; ++i) {  // uma volta que se cruza
                const float a = static_cast<float>(i) * 0.24f;
                s.pointer(app::Move, 1, 70.f + i * 6.f + 70.f * std::sin(a), 160.f - 70.f * std::cos(a), 0.5f + 0.4f * std::sin(a), t += 8);
                s.render();
                if (i % 3 == 0 || i > 33) bit = out.shot(R, s);
            }
            whole.release();
            CHECK(whole.init(gpu::Msaa{}));
            const Diff d = compare(bit, out.shot(whole, s));
            if (d.worst > 0) std::printf("aos poucos %-20s média %.3f  pior %d  longe %.2f%%\n", b.preset.id, d.mean, d.worst, d.far * 100);
            CHECK(d.worst == 0);
        }
        whole.release();
    }
    {  // com o pincel afinado, a placa pinta o mesmo que o processador, e ao vivo o mesmo que depois de largar
        int at = 0;
        for (const library::Brush& b : library::kBrushes) {
            const tune::Ref tuned = strong(b);
            if (!tuned || at++ % 6) continue;
            Diff d[2];
            for (const bool fine : {false, true}) {  // sem e com a afinação: ela não pode afastar os dois
                app::Session g, c;
                for (app::Session* s : {&g, &c}) {
                    open(*s, s == &g);
                    int64_t t = 1000;
                    s->brush = b.preset.id; s->width = 30.f; s->taper = b.preset.taper; s->hardness = b.preset.hardness;
                    if (fine) s->penTune = tuned;
                    swipe(*s, 60, 80, 420, 230, t);
                    s->render();
                }
                d[fine] = compare(out.shot(R, g), c.screen());
            }
            const bool near = d[1].mean < std::max(8.0, d[0].mean * 1.3 + 1) && d[1].far < std::max(0.08, d[0].far * 1.3 + 0.02);
            if (!near || std::getenv("VER")) std::printf("afinado %-20s sem: %.2f %.2f%%  com: %.2f %.2f%%\n", b.preset.id, d[0].mean, d[0].far * 100, d[1].mean, d[1].far * 100);
            CHECK(near);
        }
    }
    {  // vinte traços uns por cima dos outros (mais do que os canais), com opacidade, tinta lisa e borracha pelo meio
        app::Session g, c;
        for (app::Session* s : {&g, &c}) {
            open(*s, s == &g);
            int64_t t = 1000;
            for (int i = 0; i < 20; ++i) {
                const char* names[4] = {"oil", "airbrush", "caneta-b", "pencil_6b"};
                s->tool = i % 7 == 6 ? app::Tool::Eraser : app::Tool::Pen;
                s->brush = names[i % 4]; s->width = 34.f; s->eraserWidth = 26.f; s->hardness = i % 4 == 2 ? 1.f : 0.5f;
                s->color = (i % 3 == 0 ? 0xC0000000u : 0xFF000000u) | (static_cast<uint32_t>(i * 37 % 256) << 16) | (static_cast<uint32_t>(i * 91 % 256) << 8);
                swipe(*s, 60.f + i * 3, 60.f + i * 9, 420.f - i * 4, 250.f - i * 8, t);
                t += 500;
            }
            s->render();
        }
        const Diff d = compare(out.shot(R, g), c.screen());
        std::printf("vinte traços: média %.1f  pior %d  longe %.1f%%  voltas %d\n", d.mean, d.worst, d.far * 100, R.stats.rounds);
        CHECK(d.mean < 8 && d.far < 0.06);
        CHECK(R.stats.rounds > 1);
    }
    // ---- o laço: o que se vê a arrastar é o que fica, a GPU dá o mesmo que a CPU, e desfazer dá a imagem de antes ----
    const char* moved[] = {"", "pencil_hb", "lapis.6b", "oil", "airbrush", "aquarela.redondo", "luz.fogo", "natureza.grama", "ceu.nuvens", "ceu.lua-real", "luz.neon", "p_foliage"};
    for (const char* brush : moved) {
        for (const bool rubbed : {false, true}) {
            app::Session g, c;
            Image last[2], first[2];
            for (app::Session* s : {&g, &c}) {
                const bool gpu = s == &g;
                open(*s, gpu);
                s->dp = 1.f;
                auto look = [&]() { s->render(); return gpu ? out.shot(R, *s) : s->screen(); };
                int64_t t = 1000;
                s->brush = "";
                s->width = 8.f;
                s->color = 0xFF2040C0u;
                swipe(*s, 40, 260, 440, 280, t);  // o que fica quieto
                s->brush = brush; s->width = 50.f; s->color = 0xFFC03010u;
                swipe(*s, 120, 120, 260, 130, t);
                s->brush = ""; s->width = 6.f; s->color = 0xFF000000u;
                swipe(*s, 60, 60, 420, 70, t);
                if (rubbed) { s->tool = app::Tool::Eraser; s->eraserWidth = 14.f; swipe(*s, 190, 60, 195, 200, t); }
                s->tool = app::Tool::Lasso;
                const Image before = look();
                first[gpu ? 0 : 1] = before;
                const auto& strokes = s->project()->doc.drawings.at(s->layerId() < 0 ? 0 : s->project()->doc.layers[static_cast<size_t>(s->layer())].drawingAt(0)).strokes;
                const std::vector<pdoc::Stroke> were = strokes;
                // dá-se a volta ao traço do meio
                const float loop[][2] = {{85, 92}, {300, 95}, {300, 165}, {85, 165}};
                s->pointer(app::Down, 1, loop[0][0], loop[0][1], 1.f, t);
                for (int k = 1; k <= 40; ++k) {
                    const int e = k * 4 / 41;
                    const float u = k * 4.f / 41 - e;
                    s->pointer(app::Move, 1, loop[e][0] + (loop[(e + 1) % 4][0] - loop[e][0]) * u, loop[e][1] + (loop[(e + 1) % 4][1] - loop[e][1]) * u, 1.f, t += 8);
                }
                s->pointer(app::Up, 1, 85, 94, 1.f, t += 8);
                if (s->pickedCount() != 1) std::printf("%s: apanhou %zu\n", brush, s->pickedCount());
                CHECK(s->pickedCount() == 1);
                auto shown = [&]() { s->tool = app::Tool::Pen; Image i = look(); s->tool = app::Tool::Lasso; return i; };  // sem as marcas
                CHECK(shown() == before);
                // arrasta, para a meio, larga
                const int full = R.fullPaints, built = R.stats.built;
                (void)built;
                auto pull = [&](float ax, float ay, float bx, float by) {
                    s->pointer(app::Down, 1, ax, ay, 1.f, t += 300);
                    for (int k = 1; k <= 6; ++k) {
                        s->pointer(app::Move, 1, ax + (bx - ax) * k / 6, ay + (by - ay) * k / 6, 1.f, t += 16);
                        look();
                        if (gpu && k > 2) { CHECK(R.stats.built == 0); }
                    }
                    const Image live = shown();
                    s->pointer(app::Up, 1, bx, by, 1.f, t += 16);
                    const Image kept = shown();
                    const Diff d = compare(live, kept);
                    if (d.worst > 1) std::printf("%s %s: ao largar muda %d\n", brush, gpu ? "gpu" : "cpu", d.worst);
                    CHECK(d.worst <= 1);
                    return kept;
                };
                const Image slid = pull(230, 130, 270, 170);  // longe do ponto de rodar, que está ao meio
                CHECK(slid != before);
                if (gpu) CHECK(R.fullPaints == full);
                CHECK(s->mirrorPicked());
                last[gpu ? 0 : 1] = shown();
                // desfazer tudo o que o laço fez
                CHECK(s->undo());
                CHECK(shown() == slid);
                CHECK(s->picked());
                CHECK(s->undo());
                CHECK(shown() == before);
                CHECK(s->pickedCount() == 1);
                CHECK(strokes.size() == were.size());
                for (size_t k = 0; k < were.size() && k < strokes.size(); ++k) CHECK(strokes[k].place == were[k].place && strokes[k].pts.size() == were[k].pts.size());
                CHECK(s->redo() && shown() == slid && s->redo() && shown() == last[gpu ? 0 : 1]);
                // cancelar a meio (segundo dedo) deixa tudo como estava
                const Image now = shown();
                s->pointer(app::Down, 1, 270, 170, 1.f, t += 300);
                s->pointer(app::Move, 1, 330, 200, 1.f, t += 16);
                CHECK(s->lifted());
                look();
                s->pointer(app::Down, 2, 400, 250, 1.f, t += 16);
                CHECK(!s->lifted());
                s->pointer(app::Up, 2, 400, 250, 1.f, t += 500);
                s->pointer(app::Up, 1, 300, 200, 1.f, t += 16);
                CHECK(shown() == now);
                CHECK(s->pickedCount() == 1);
                // copiar para outro frame: a mesma imagem no mesmo sítio
                CHECK(s->duplicatePicked() && s->undo() && shown() == now);
                CHECK(s->copyPicked() && s->addFrame() && s->paste() && s->pickedCount() == 1);
                look();
                s->undo(); s->undo();
                CHECK(s->frame() == 0 && shown() == now);
            }
            // a diferença entre as duas é a que já havia antes de o laço mexer (as bordas: 4 amostras aqui, cobertura exata na CPU)
            const Diff d = compare(last[0], last[1]), was = compare(first[0], first[1]);
            std::printf("laço %-18s %s média %.1f (antes %.1f), pior %d (%d), longe %.3f (%.3f)\n", brush, rubbed ? "apagado" : "inteiro", d.mean, was.mean, d.worst, was.worst, d.far, was.far);
            CHECK(d.mean < was.mean + 1.5 && d.far < was.far + 0.02);
        }
    }

    // ---- cortar pelo risco: enquanto nada sai do sítio a imagem é a mesma, amostra a amostra; depois é a que a CPU dá ----
    for (const char* brush : {"", "caneta-b", "oil", "airbrush", "lapis.6b", "natureza.grama", "ceu.nuvens", "bristle_eraser", "balde"}) {
        const bool fill = std::string(brush) == "balde";
        app::Session g, c;
        Image cut[2], whole[2];
        for (app::Session* s : {&g, &c}) {
            const bool gpu = s == &g;
            open(*s, gpu);
            int64_t t = 1000;
            auto look = [&]() { s->render(); return gpu ? out.shot(R, *s) : s->screen(); };
            s->brush = fill ? "" : brush; s->width = 40.f; s->color = 0xFFC03010u;
            swipe(*s, 60, 100, 400, 120, t);
            s->brush = ""; s->width = 5.f; s->color = 0xFF000000u;
            swipe(*s, 60, 140, 400, 90, t);
            const int64_t d = s->project()->doc.layers[static_cast<size_t>(s->layer())].drawingAt(0);
            if (fill) {
                const float box[] = {80, 60, 300, 60, 300, 200, 80, 200};
                CHECK(dlasso::fillInside(*s->editor(), *s->project(), d, W, H, box, 4, 0xFF20A040u));
            }
            whole[gpu] = look();
            const std::vector<float> a = {120.3f, 40.f, 240.7f, 52.2f, 231.1f, 170.9f, 110.f, 180.4f}, b = {200.f, 60.f, 330.f, 70.f, 320.f, 160.f, 210.f, 150.f}, hole = {150.f, 70.f, 180.f, 70.f, 170.f, 150.f};
            // uma vez com um risco só, outra com três (dois juntos, menos um), e o pedaço cortado outra vez
            dlasso::Picked p = dlasso::select(*s->project(), d, a.data(), 4);
            CHECK(p.split() && dlasso::split(*s->editor(), *s->project(), d, &p));
            if (gpu) { const Diff e = compare(look(), whole[1]); if (e.worst) std::printf("cortar %s: %d\n", brush, e.worst); CHECK(e.worst <= 1); }
            CHECK(s->undo());
            p = dlasso::select(*s->project(), d, a.data(), 4);
            p = dlasso::select(*s->project(), d, b.data(), 4, p, dlasso::Join::Add);
            p = dlasso::select(*s->project(), d, hole.data(), 3, p, dlasso::Join::Take);
            CHECK(p.split() && dlasso::split(*s->editor(), *s->project(), d, &p));
            dlasso::Picked q = dlasso::select(*s->project(), d, b.data(), 4);
            CHECK(dlasso::split(*s->editor(), *s->project(), d, &q));
            if (gpu) { const Diff e = compare(look(), whole[1]); if (e.worst) std::printf("cortar mais %s: %d\n", brush, e.worst); CHECK(e.worst <= 1); }
            CHECK(dlasso::transform(*s->editor(), *s->project(), d, &q, Xform::around(250.f, 200.f, 1.3f, 0.5f)));
            cut[gpu] = look();
        }
        const Diff was = compare(whole[1], whole[0]), now = compare(cut[1], cut[0]);
        if (now.mean > was.mean + 2 || now.far > was.far + 0.05) std::printf("cortado %-16s média %.1f (antes %.1f), longe %.3f (%.3f)\n", brush, now.mean, was.mean, now.far, was.far);
        CHECK(now.mean < was.mean + 2.5 && now.far < was.far + 0.06);
    }
    // ---- com uma área da varinha marcada: o risco ao vivo já sai cortado, é o que fica, e a GPU dá o mesmo que a CPU ----
    for (const char* brush : {"", "oil", "lapis.6b", "airbrush", "natureza.grama"}) {
        Image live[2], done[2];
        for (const bool gpu : {true, false}) {
            app::Session s;
            open(s, gpu);
            int64_t t = 1000;
            auto look = [&]() { s.render(); return gpu ? out.shot(R, s) : s.screen(); };
            s.snapShapes = false;
            s.brush = ""; s.width = 60.f; s.color = 0xFF202020u;
            swipe(s, 100, 120, 380, 120, t);
            s.tool = app::Tool::Lasso; s.lassoWand = true;
            s.pointer(app::Down, 1, 240, 120, 1.f, t += 400);
            s.pointer(app::Up, 1, 240, 120, 1.f, t += 8);
            CHECK(s.area());
            s.tool = app::Tool::Pen;
            const Image before = look();  // já com o tracejado, que é a GPU que pinta
            s.brush = brush; s.width = 40.f; s.color = 0xFFC03010u;
            swipe(s, 240, 30, 240, 120, t, false);
            look();  // a meio: a imagem seguinte só refaz o que mudou
            for (int k = 1; k <= 10; ++k) s.pointer(app::Move, 1, 240, 120 + 10.f * static_cast<float>(k), 0.7f, t += 8);
            live[gpu] = look();
            s.pointer(app::Up, 1, 240, 220, 0.7f, t += 8);
            done[gpu] = look();
            size_t outside = 0;
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) if (y < 85 || y > 155) { const size_t i = (static_cast<size_t>(y) * W + static_cast<size_t>(x)) * 4; outside += std::abs(live[gpu][i + 1] - before[i + 1]) > 1 || std::abs(done[gpu][i + 1] - before[i + 1]) > 1; }
            const Diff same = compare(live[gpu], done[gpu]);
            CHECK(!outside && same.mean < 0.6 && compare(done[gpu], before).worst > 80);
            s.unpick();
            done[gpu] = look();
            if (outside || same.mean >= 0.6) std::printf("área %s gpu %d: fora %zu, vivo-fica %d\n", brush, gpu, outside, same.worst);
        }
        const Diff e = compare(done[1], done[0]);
        CHECK(e.mean < 6);
        if (e.mean >= 6) std::printf("área %s: média %.1f\n", brush, e.mean);
    }

    // ---- esticar e pôr em perspetiva: a GPU leva os pontos, a CPU os píxeis; tem de dar o mesmo desenho ----
    for (const char* brush : {"", "caneta-b", "oil", "airbrush", "lapis.6b", "natureza.grama", "ceu.nuvens", "bristle_eraser", "balde"}) {
        const bool fill = std::string(brush) == "balde";
        const float box[8] = {60, 60, 420, 60, 420, 200, 60, 200}, lean[8] = {60, 60, 420, 110, 420, 170, 60, 290};
        const Xform moves[3] = {Xform::stretch(60.f, 60.f, 0.6f, 1.7f), Xform::corners(box, lean), Xform::stretch(100.f, 40.f, 1.4f, 1.0f)};
        for (int k = 0; k < 3; ++k) {
            app::Session g, c;
            Image was[2], now[2];
            for (app::Session* s : {&g, &c}) {
                const bool gpu = s == &g;
                open(*s, gpu);
                int64_t t = 1000;
                auto look = [&]() { s->render(); return gpu ? out.shot(R, *s) : s->screen(); };
                s->width = 9.f; s->color = 0xFF000000u;
                swipe(*s, 60, 170, 400, 90, t);
                s->brush = fill ? "" : brush; s->width = 40.f; s->color = 0xFFC03010u;
                if (!fill) swipe(*s, 60, 100, 400, 120, t);
                const int64_t d = s->project()->doc.layers[static_cast<size_t>(s->layer())].drawingAt(0);
                if (fill) {
                    const float area[] = {80, 60, 300, 60, 300, 200, 80, 200};
                    CHECK(dlasso::fillInside(*s->editor(), *s->project(), d, W, H, area, 4, 0xFF20A040u));
                }
                was[gpu] = look();
                std::vector<float> a = {-999, -999, 999, -999, 999, 999, -999, 999};
                if (k == 2) a = {120.3f, 40.f, 240.7f, 52.2f, 231.1f, 170.9f, 110.f, 180.4f};  // esticar só um pedaço cortado
                dlasso::Picked p = dlasso::select(*s->project(), d, a.data(), 4);
                CHECK(dlasso::transform(*s->editor(), *s->project(), d, &p, moves[k]));
                now[gpu] = look();
                if (gpu && argc > 1) { std::ofstream f(std::string(argv[1]) + "/dobra-" + (*brush ? brush : "liso") + std::to_string(k) + ".ppm", std::ios::binary); f << "P6 " << W << " " << H << " 255\n"; for (size_t i = 0; i < now[1].size(); i += 4) f.write(reinterpret_cast<const char*>(&now[1][i]), 3); }
                if (gpu && k < 2) {  // e de volta ao sítio é o que era
                    CHECK(dlasso::transform(*s->editor(), *s->project(), d, &p, moves[k].inverse()));
                    const Diff e = compare(look(), was[1]);
                    if (e.mean > 1.5) std::printf("voltar %s %d: %.2f, pior %d\n", brush, k, e.mean, e.worst);
                    CHECK(e.mean <= 1.5);
                }
            }
            const Diff a = compare(was[1], was[0]), b = compare(now[1], now[0]);
            if (b.mean > a.mean + 3 || b.far > a.far + 0.08) std::printf("dobrado %-16s %d média %.1f (antes %.1f), longe %.3f (%.3f)\n", brush, k, b.mean, a.mean, b.far, a.far);
            CHECK(b.mean < a.mean + 7 && b.far < a.far + 0.16);  // a erva na CPU é um pouco mais mole: passa por um quadro
        }
    }
    {   // uma dobra que não dobra nada (aumentar por igual) é o mesmo que aumentar
        for (const char* brush : {"", "oil", "airbrush", "lapis.6b", "ceu.nuvens", "natureza.grama"}) {
            Image px[2];
            for (const int k : {0, 1}) {
                app::Session s;
                open(s, true);
                int64_t t = 1000;
                s.brush = brush; s.width = 30.f; s.color = 0xFF203040u;
                swipe(s, 60, 100, 300, 120, t);
                Xform X = Xform::around(60.f, 60.f, 1.2f, 0.f);
                if (k) { X.bent = true; }
                const int64_t d = s.project()->doc.layers[static_cast<size_t>(s.layer())].drawingAt(0);
                CHECK(s.editor()->placeStrokes(d, {0}, X));
                s.render();
                px[k] = out.shot(R, s);
            }
            const Diff e = compare(px[0], px[1]);
            if (e.worst > 2) std::printf("dobra nula %s: %d\n", brush, e.worst);
            CHECK(e.worst <= 2);
        }
    }
    {   // mais traços cortados do que marcas há no stencil
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        s.snapShapes = false;
        s.width = 3.f;
        for (int i = 0; i < 300; ++i) swipe(s, 40.f, 20.f + i * 0.9f, 440.f, 24.f + i * 0.9f, t);
        s.render();
        const Image before = out.shot(R, s);
        const int64_t d = s.project()->doc.layers[static_cast<size_t>(s.layer())].drawingAt(0);
        const std::vector<float> a = {120.3f, 10.f, 240.7f, 12.2f, 231.1f, 310.9f, 110.f, 300.4f};
        const auto t0 = std::chrono::steady_clock::now();
        dlasso::Picked p = dlasso::select(*s.project(), d, a.data(), 4);
        const auto t1 = std::chrono::steady_clock::now();
        CHECK(p.seen.size() == 300 && dlasso::lift(*s.editor(), *s.project(), d, &p));
        const auto t2 = std::chrono::steady_clock::now();
        s.render();
        CHECK(compare(before, out.shot(R, s)).worst <= 1);
        std::printf("300 traços: escolher %.0f ms, partir %.0f ms\n", std::chrono::duration<double, std::milli>(t1 - t0).count(), std::chrono::duration<double, std::milli>(t2 - t1).count());
    }

    // ---- aumentar com o laço é o mesmo que fazer zoom: nada se estica, tudo se calcula de novo ----
    for (const char* brush : moved) {
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        s.brush = brush; s.width = 12.f; s.color = 0xFF000000u;
        swipe(s, 20, 30, 90, 40, t);
        const int64_t d = s.project()->doc.layers[static_cast<size_t>(s.layer())].drawingAt(0);
        Xform big;
        big.scale = 5.f; big.ox = -60.f; big.oy = -40.f;
        s.setView(big);
        s.render();
        const Image zoomed = out.shot(R, s);
        s.setView(Xform{});
        s.render();
        out.shot(R, s);  // a malha normal já está feita: tem de se refazer mais fina
        dlasso::Picked what;
        what.seen = {0};
        CHECK(dlasso::transform(*s.editor(), *s.project(), d, &what, big));
        s.render();
        const Diff e = compare(zoomed, out.shot(R, s));
        // só na borda dos traços de malha pode haver diferença: a malha é 8 vezes mais fina em vez de 5
        if (e.worst > 40 || e.far > 0.005) std::printf("aumentar %-18s média %.2f, pior %d, longe %.4f\n", brush, e.mean, e.worst, e.far);
        CHECK(e.mean < 1.0 && e.far <= 0.005);
    }

    // ---- imagens: a GPU mostra-as como a CPU, em qualquer vista, e envia cada uma uma só vez ----
    photo::others() = [](const uint8_t* d, size_t n, png::Image* o) {  // um formato de brincar: "CRU", largura, altura, píxeis
        if (n < 11 || std::memcmp(d, "CRU", 3)) return false;
        int32_t wh[2];
        std::memcpy(wh, d + 3, 8);
        o->w = wh[0]; o->h = wh[1];
        o->rgba.assign(d + 11, d + n);
        return true;
    };
    {
        const int32_t wh[2] = {640, 400};
        std::vector<uint8_t> file(11 + 640 * 400 * 4);
        std::memcpy(file.data(), "CRU", 3); std::memcpy(&file[3], wh, 8);
        for (int y = 0; y < 400; ++y) for (int x = 0; x < 640; ++x) {
            uint8_t* o = &file[11 + (static_cast<size_t>(y) * 640 + x) * 4];
            const bool ring = std::hypot(x - 320.f, y - 200.f) < 90.f, line = x % 40 < 3 || y % 40 < 3;
            o[0] = line ? 20 : static_cast<uint8_t>(x * 200 / 640); o[1] = static_cast<uint8_t>(y * 200 / 400); o[2] = 120; o[3] = ring ? 0 : 255;
        }
        app::Session g, c;
        for (app::Session* s : {&g, &c}) { open(*s, s == &g); CHECK(s->placeImage(file, 640, 400) && s->pickedCount() == 1); s->unpick(); s->tool = app::Tool::Pen; }
        auto same = [&](const char* what) {
            g.render(); c.render();
            for (int i = 0; i < 400 && (R.wants() || photo::opener().working()); ++i) { out.shot(R, g); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
            const Diff e = compare(out.shot(R, g), c.screen());
            if (e.mean > 4 || e.far > 0.03) std::printf("imagem, %s: média %.1f, longe %.3f\n", what, e.mean, e.far);
            CHECK(e.mean <= 6 && e.far <= 0.06);
            CHECK(R.stats.cpu == 0);
            if (argc > 1) { static int n = 0; std::ofstream f(std::string(argv[1]) + "/img" + std::to_string(n++) + ".ppm", std::ios::binary); f << "P6 " << 2 * W << " " << H << " 255\n"; const Image a = out.shot(R, g), b = c.screen(); for (int y = 0; y < H; ++y) for (const Image* i : {&a, &b}) for (int x = 0; x < W; ++x) f.write(reinterpret_cast<const char*>(&(*i)[(static_cast<size_t>(y) * W + x) * 4]), 3); }
        };
        same("inteira");
        for (const float z : {0.35f, 0.7f, 1.7f, 6.f}) {
            Xform v; v.scale = z; v.ox = 40 - 60 * z; v.oy = 30 - 40 * z; v.angle = z > 1.f ? 0.4f : 0.f;
            for (app::Session* s : {&g, &c}) s->setView(v);
            same("com zoom");
        }
        for (app::Session* s : {&g, &c}) s->setView(Xform{});
        const float from[8] = {0, 0, W, 0, W, H, 0, H}, to[8] = {40, 20, W - 30, 60, W - 60, H - 40, 20, H - 90};
        for (app::Session* s : {&g, &c}) {
            const int64_t d = s->project()->doc.layers[static_cast<size_t>(s->layer())].drawingAt(0);
            const float all[8] = {-999, -999, 999, -999, 999, 999, -999, 999};
            dlasso::Picked p = dlasso::select(*s->project(), d, all, 4);
            CHECK(p.seen.size() == 1 && dlasso::transform(*s->editor(), *s->project(), d, &p, Xform::corners(from, to)));
        }
        same("em perspetiva");
        // cortada em dois e copiada para outro frame: a mesma textura
        const std::vector<float> a = {120.3f, 0.f, 240.7f, -10.f, 231.1f, 400.f, 110.f, 400.f};
        for (app::Session* s : {&g, &c}) {
            const int64_t d = s->project()->doc.layers[static_cast<size_t>(s->layer())].drawingAt(0);
            dlasso::Picked p = dlasso::select(*s->project(), d, a.data(), 4);
            CHECK(p.split() && dlasso::transform(*s->editor(), *s->project(), d, &p, Xform::shift(30.f, 25.f)));
        }
        same("cortada");
        // abre-se noutro fio, à frente de quem lá chega: outro projeto, com uma imagem diferente em cada um de quatro frames
        const uint64_t before = photo::opener().arrivals();
        app::Session m;
        open(m, true);
        m.beginImages();
        for (int k = 0; k < 4; ++k) { file[11 + 200 * 4] = static_cast<uint8_t>(k); CHECK(m.addImage(file, 640, 400, 1)); }
        m.endImages();
        const int first = m.frame();
        m.render();
        out.shot(R, m);
        for (int i = 0; i < 400 && (R.wants() || photo::opener().working()); ++i) { if (R.wants()) out.shot(R, m); else std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        CHECK(!R.wants() && !photo::opener().working());
        const uint64_t opened = photo::opener().arrivals();
        CHECK(opened - before == 3);  // a que se vê e as duas seguintes
        m.unpick();
        m.setFrame(first + 1); m.render(); out.shot(R, m);
        CHECK(R.stats.images == 1 && photo::opener().arrivals() <= opened + 1);
        // uma que não se abre não rebenta nem fica a pedir para sempre
        const std::vector<uint8_t> bad = {9, 9, 9, 9};
        m.setFrame(first); m.tool = app::Tool::Pen;
        CHECK(m.placeImage(bad, 100, 50));
        for (int i = 0; i < 400; ++i) { m.render(); out.shot(R, m); if (!R.wants() && !photo::opener().working()) break; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
        CHECK(!R.wants());
    }

    // ---- os atalhos (quadradinhos, uma só passagem) dão a mesma imagem que o caminho comprido, de perto, de longe e rodado ----
    for (int kind = 0; kind < 4; ++kind) {
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        const char* names[4] = {"giz.bastao", "caneta-b", "airbrush", "lapis.6b"};
        auto line = [&](int i) {
            s.tool = app::Tool::Pen;
            s.brush = names[i % 4]; s.width = 14.f + 16.f * (i % 3); s.hardness = 0.7f;
            s.color = (i % 3 == 1 ? 0xA0000000u : 0xFF000000u) | (static_cast<uint32_t>(i * 67 % 256) << 16) | static_cast<uint32_t>(i * 41 % 256);
            swipe(s, 30.f + i * 11, 40.f + i * 21, 450.f - i * 9, 280.f - i * 17, t);
            t += 500;
        };
        for (int i = 0; i < 5; ++i) line(i);
        s.color = 0xFF20C0E0u;
        s.bucketAt(12.f, 12.f);
        s.color = 0x9060E020u;
        s.bucketAt(240.f, 305.f);
        for (int i = 5; i < 9; ++i) line(i);
        if (kind == 1) { s.tool = app::Tool::Eraser; s.eraserWidth = 30.f; swipe(s, 40, 160, 440, 150, t); t += 500; line(9); }
        if (kind == 2) { s.color = 0xFFE0E040u; s.bucketAt(12.f, 12.f); line(10); }
        if (kind == 3) { s.drawMode = 1; line(9); s.drawMode = 2; line(10); s.drawMode = 0; }  // só dentro, e por trás
        gpu::Renderer L;
        CHECK(L.init(gpu::Msaa{}));
        L.shortcuts = false;
        int worst = 0;
        double far = 0;
        for (const float zoom : {0.12f, 0.35f, 0.6f, 1.f, 1.7f, 4.f, 11.f})
            for (const float turn : {0.f, 0.6f}) {
                Xform X;
                X.scale = zoom; X.angle = turn;
                float cx = 0, cy = 0;
                X.apply(W * 0.45f, H * 0.4f, &cx, &cy);
                X.ox = W * 0.5f - cx; X.oy = H * 0.5f - cy;
                s.setView(X);
                s.render();
                const Diff d = compare(out.shot(R, s), out.shot(L, s));
                worst = std::max(worst, d.worst);
                far = std::max(far, d.far);
                if (d.worst > 5) { std::printf("FALHA atalhos %d, zoom %.2f, rotação %.1f: média %.2f, pior %d, longe %.4f\n", kind, zoom, turn, d.mean, d.worst, d.far); ++fails; }
            }
        // um traço novo por cima de um desenho com balde junta-se ao que está pintado
        s.setView(Xform{});
        s.render();
        out.shot(R, s);
        const int full = R.fullPaints, more = R.appendPaints;
        line(11);
        s.render();
        const Image now = out.shot(R, s);
        CHECK(R.fullPaints == full && R.appendPaints == more + 1);
        const Diff d = compare(now, out.shot(L, s));
        std::printf("atalhos %d: pior %d, longe %.4f; traço a mais: pior %d\n", kind, worst, far, d.worst);
        if (kind == 3) for (const int mode : {0, 1, 2}) {  // o que se vê com o dedo no ecrã é o que fica
            s.drawMode = mode; s.brush = "caneta-b"; s.width = 26.f; s.smoothing = 0.f; s.stabilizer = 0.f; s.taper = 0.f; s.color = 0xFFF02040u;
            t += 500;
            const float end = 110.f + 70.f * mode + 14.f * std::sin(12.f);
            swipe(s, 20.f, 90.f + 70.f * mode, 460.f, 110.f + 70.f * mode, t, false);
            s.pointer(app::Move, 1, 460.f, end, 0.7f, t += 8);
            s.render();
            const Image live = out.shot(R, s);
            s.pointer(app::Up, 1, 460.f, end, 0.7f, t += 8);
            s.render();
            const Image left = out.shot(R, s);
            const Diff kept = compare(live, left), anew = compare(left, out.shot(L, s));
            std::printf("modo %d com balde: largado pior %d, de novo pior %d\n", mode, kept.worst, anew.worst);
            CHECK(kept.worst <= 1 && anew.worst <= 8);  // de novo: arredondamento de várias tintas transparentes
        }
        CHECK(d.worst <= 5);  // só arredondamento: as tintas transparentes juntam-se noutra ordem
        L.release();
    }

    // ---- uma camada que mantém o desenho: a cópia aproveita o que já está pintado, e vê-se o mesmo que lido do princípio ----
    {
        app::Session s;
        open(s, true);
        s.dp = 1.f;
        int64_t t = 1000;
        for (int i = 0; i < 160; ++i) {
            s.brush = i % 4 == 0 ? "pencil_hb" : i % 9 == 0 ? "caneta-b" : "";
            s.width = 6.f;
            s.color = 0xFF000000u | static_cast<uint32_t>(i * 9973);
            swipe(s, 20.f + (i * 37) % 300, 20.f + (i * 53) % 250, 80.f + (i * 71) % 380, 20.f + (i * 91) % 280, t);
        }
        s.bucketAt(5, 5);
        s.keepDrawing(s.layer(), true);
        s.render();
        const Image word = out.shot(R, s);
        const int full = R.fullPaints, had = R.inherited;
        CHECK(s.addFrame());
        s.render();
        const Image copy = out.shot(R, s);
        std::printf("manter: pior %d, herdados %d, pintados %d, feitos %d\n", compare(word, copy).worst, R.inherited - had, R.fullPaints - full, R.stats.built);
        CHECK(compare(word, copy).worst == 0 && R.inherited == had + 1 && R.fullPaints == full && R.stats.built == 0);
        // apagar um bocado e enchê-lo de outra cor, com o dedo no ecrã e depois de largar
        s.tool = app::Tool::Eraser; s.eraserWidth = 40.f;
        swipe(s, 60.f, 150.f, 400.f, 160.f, t);
        s.render();
        const Image less = out.shot(R, s);
        s.tool = app::Tool::Pen;
        CHECK(s.bucketAt(200, 155));
        s.render();
        const Image filled = out.shot(R, s);
        R.release();
        CHECK(R.init(gpu::Msaa{}));
        const Diff again = compare(filled, out.shot(R, s));
        CHECK(compare(word, less).worst > 60 && again.worst <= 5);
        s.setFrame(0);
        s.render();
        const Diff back = compare(word, out.shot(R, s));  // o de trás ficou como estava
        std::printf("manter: cópia lida de novo pior %d, o de trás pior %d\n", again.worst, back.worst);
        CHECK(back.worst <= 5);
    }

    // ---- um desenho cheio, com balde e borrachas: o que está quieto pinta-se uma vez só ----
    {
        app::Session s;
        open(s, true);
        s.dp = 1.f;
        int64_t t = 1000;
        for (int i = 0; i < 160; ++i) {
            s.brush = i % 4 == 0 ? "pencil_hb" : "";
            s.width = 4.f;
            s.color = 0xFF000000u | static_cast<uint32_t>(i * 9973);
            swipe(s, 20.f + (i * 37) % 300, 20.f + (i * 53) % 250, 80.f + (i * 71) % 380, 20.f + (i * 91) % 280, t);
        }
        for (int i = 0; i < 6; ++i) s.bucketAt(40.f + 70 * i, 150.f);
        s.tool = app::Tool::Lasso;
        s.render();
        out.shot(R, s);
        s.pointer(app::Down, 1, 20.f + (80 * 37) % 300, 20.f + (80 * 53) % 250, 1.f, t += 400);
        s.pointer(app::Up, 1, 20.f + (80 * 37) % 300, 20.f + (80 * 53) % 250, 1.f, t += 8);
        CHECK(s.pickedCount() == 1);
        const std::vector<marks::Mark> m = s.marks();
        const float x = 20.f + (80 * 37) % 300, y = 20.f + (80 * 53) % 250;
        s.pointer(app::Down, 1, x, y, 1.f, t += 400);
        double first = 0, rest = 0;
        for (int k = 1; k <= 20; ++k) {
            s.pointer(app::Move, 1, x + 6.f * k, y + 2.f * k, 1.f, t += 16);
            const auto at = std::chrono::steady_clock::now();
            s.render();
            out.shot(R, s);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count();
            if (k <= 2) first = std::max(first, ms); else rest += ms / 18;
            CHECK(s.lifted());
            if (k > 2) CHECK(R.stats.flat + R.stats.textured + R.stats.fills <= 60);
        }
        std::printf("desenho cheio, a arrastar: primeira %.1f ms, depois %.1f ms por imagem (%d itens repintados)\n", first, rest, R.stats.flat + R.stats.textured + R.stats.fills);
        s.pointer(app::Up, 1, x + 120, y + 40, 1.f, t += 8);
        const int full = R.fullPaints;
        s.render();
        out.shot(R, s);
        CHECK(R.fullPaints == full);
        CHECK(s.undo());
        s.render();
        const auto at = std::chrono::steady_clock::now();
        out.shot(R, s);
        std::printf("desfazer: %.1f ms, %d itens calculados\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count(), R.stats.built);
        CHECK(R.stats.built == 0);
    }

    // ---- exportar: outro Renderer pinta o mesmo que o ecrã, sem lhe mexer; ao dobro do tamanho é desenhado de novo, não esticado ----
    {
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        for (const char* b : {"caneta-b", "pencil_6b", "luz.neon", "natureza.grama", "ceu.nuvens"}) { s.brush = b; s.width = 24; s.color = 0xFF2040C0u; swipe(s, 60, 60.f + 40 * static_cast<float>(t % 5), 420, 240, t); }
        s.color = 0xFFE0A020u; s.bucketAt(10, 10);
        s.addFrame(); s.brush = "caneta-b"; swipe(s, 60, 200, 400, 60, t);
        s.selectCell(s.layer(), 0);
        s.render();
        const Image screen = out.shot(R, s);
        gpu::Renderer F;
        CHECK(F.init(gpu::Msaa{}));
        std::vector<uint8_t> film, other, again;
        CHECK(F.film(s, 0, Xform{}, W, H, &film));
        CHECK(film.size() == screen.size() && std::memcmp(film.data(), screen.data(), film.size()) == 0);
        CHECK(F.film(s, 1, Xform{}, W, H, &other) && other != film);
        const int painted = R.fullPaints;
        CHECK(out.shot(R, s) == screen && R.fullPaints == painted);
        // o conta-gotas lê o que já está no ecrã: a mesma imagem, sem pintar nada de novo nem mexer no que se vê, e sem fantasmas
        CHECK(R.screen(s, &again) && again == screen && R.fullPaints == painted);
        s.onion = true;
        CHECK(R.screen(s, &again) && again == screen);
        s.onion = false;
        CHECK(out.shot(R, s) == screen && R.fullPaints == painted);
        s.onion = true;
        CHECK(F.film(s, 1, Xform{}, W, H, &again) && again == other);  // sem fantasmas
        s.onion = false;
        {   // sem o papel: posto sobre branco dá a mesma imagem, e onde não há desenho não há nada
            Image bare;
            CHECK(F.film(s, 1, Xform{}, W, H, &bare, true) && bare.size() == other.size());
            int worst = 0, none = 0;
            for (size_t i = 0; i < bare.size(); i += 4) { none += bare[i + 3] == 0; for (size_t k = 0; k < 3; ++k) worst = std::max(worst, std::abs(bare[i + k] + 255 - bare[i + 3] - other[i + k])); }
            CHECK(worst <= 3 && none > W * H / 2 && none < W * H);
        }
        Xform two; two.scale = 2;
        CHECK(F.film(s, 0, two, 2 * W, 2 * H, &again));
        Image half(screen.size(), 255);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) for (int k = 0; k < 3; ++k) {
            const size_t a = (static_cast<size_t>(2 * y) * 2 * W + 2 * x) * 4 + static_cast<size_t>(k), b = a + 2 * W * 4;
            half[(static_cast<size_t>(y) * W + x) * 4 + static_cast<size_t>(k)] = static_cast<uint8_t>((again[a] + again[a + 4] + again[b] + again[b + 4]) / 4);
        }
        const Diff d = compare(averaged(half, W, H), averaged(screen, W, H));
        std::printf("exportar ao dobro: diferença média %.2f\n", d.mean);
        CHECK(d.mean < 6);
        // e na CPU, para quem não tem GPU
        const cover::Picture cpu = cover::paint(cover::sceneAt(s, 0, Xform{}, W, H));
        const Diff e = compare(averaged(cpu.rgba, W, H), averaged(screen, W, H));
        std::printf("exportar na CPU: diferença média %.2f\n", e.mean);
        CHECK(e.mean < 6);
        F.release();
        CHECK(!gpu::Renderer::failed() && out.shot(R, s) == screen);
    }

    // ---- movimento por keyframes: a GPU e a CPU põem a camada e a câmara no mesmo sítio, a desenhar, a reproduzir e a exportar ----
    {
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        for (const char* b : {"caneta-b", "pencil_6b"}) { s.brush = b; s.width = 24; s.color = 0xFF2040C0u; swipe(s, 80, b[0] == 'c' ? 80.f : 140.f, 260, 120, t); }
        CHECK(s.beginMoving(app::Session::Moving::Layer));
        s.toggleKey();
        s.setFrame(8);
        for (const int a : {app::Down, app::Move, app::Move, app::Up}) s.pointer(a, 1, a == app::Down ? 160.f : 230.f, a == app::Down ? 100.f : 150.f, 1.f, t += 16);
        s.previewFade(0.5f);
        s.endMotion(true);
        s.endMoving();
        CHECK(s.length() == 9);
        CHECK(s.beginMoving(app::Session::Moving::Camera));
        s.toggleKey();
        s.setFrame(8);
        for (const int a : {app::Down, app::Move, app::Move, app::Up}) s.pointer(a, 1, a == app::Down ? 160.f : 190.f, a == app::Down ? 100.f : 130.f, 1.f, t += 16);
        s.endMoving();
        const auto both = [&](const char* what) {
            s.render();
            const Image g = out.shot(R, s);
            const cover::Picture c = cover::paint(cover::sceneAt(s, s.frame(), s.seen(), W, H));
            const Diff d = compare(averaged(g, W, H), averaged(c.rgba, W, H));
            std::printf("movimento, %s: diferença média %.2f\n", what, d.mean);
            return d.mean;
        };
        Image last;
        for (const int f : {0, 4, 8}) {
            s.setFrame(f);
            CHECK(both("a desenhar") < 6);
            const Image now = out.shot(R, s);
            CHECK(now != last);
            last = now;
            CHECK(out.shot(R, s) == now);
            std::vector<uint8_t> film;
            gpu::Renderer F;
            CHECK(F.init(gpu::Msaa{}));
            CHECK(F.film(s, f, s.through(Xform{}, f), W, H, &film));
            const cover::Picture c = cover::paint(cover::sceneAt(s, f, s.through(Xform{}, f), W, H));
            const Diff d = compare(averaged(film, W, H), averaged(c.rgba, W, H));
            std::printf("movimento, a exportar: diferença média %.2f\n", d.mean);
            CHECK(d.mean < 6);
            F.release();
        }
    }

    // ---- os ossos: o desenho dobrado é o mesmo na GPU, na CPU e no filme, com qualquer pincel, balde, borracha e zoom ----
    {
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        s.brush = "caneta-b"; s.width = 40; s.color = 0xFFC07030u;
        swipe(s, 80, 160, 400, 160, t);
        s.brush = "hb"; s.width = 24; s.color = 0xFF3060A0u;
        swipe(s, 90, 130, 390, 130, t);
        s.brush = "caneta-b"; s.width = 6; s.color = 0xFF202020u;
        swipe(s, 90, 185, 390, 185, t);
        s.tool = app::Tool::Eraser; s.eraserWidth = 10;
        swipe(s, 200, 120, 200, 200, t);
        s.tool = app::Tool::Pen;
        const Image flat = out.shot(R, s);
        CHECK(s.beginMoving(app::Session::Moving::Bones) && s.building());
        swipe(s, 90, 160, 240, 160, t);
        CHECK(s.rig().size() == 1);
        swipe(s, 240, 160, 390, 160, t);
        CHECK(s.rig().size() == 2 && s.rig()[1].parent == s.rig()[0].id);
        s.endMoving();
        CHECK(out.shot(R, s) == flat);  // com ossos mas sem pose, nada muda
        CHECK(s.beginMoving(app::Session::Moving::Bones) && !s.building());
        swipe(s, 390, 160, 300, 60, t);  // dobra
        CHECK(s.motionNow().keys.size() == 1);
        s.setFrame(8);
        swipe(s, 300, 60, 330, 230, t);
        CHECK(s.motionNow().keys.size() == 2);
        s.endMoving();
        const auto same = [&](const char* what) {
            for (const int f : {0, 4, 8}) {
                s.setFrame(f);
                s.render();
                const Image g = out.shot(R, s);
                CHECK(out.shot(R, s) == g);
                CHECK(g != flat);
                const cover::Picture c = cover::paint(cover::sceneAt(s, f, s.seen(), W, H));
                Image film;
                gpu::Renderer F;
                CHECK(F.init(gpu::Msaa{}) && F.film(s, f, s.seen(), W, H, &film));
                F.release();
                const Diff a = compare(averaged(film, W, H), averaged(c.rgba, W, H));
                std::printf("ossos, %s, frame %d: GPU e CPU, diferença média %.2f\n", what, f, a.mean);
                CHECK(a.mean < 6);
                if (argc > 1) { std::ofstream o(std::string(argv[1]) + "/ossos-" + what + std::to_string(f) + ".ppm", std::ios::binary); o << "P6 " << 2 * W << " " << H << " 255\n"; for (int y = 0; y < H; ++y) for (const uint8_t* p : {static_cast<const uint8_t*>(film.data()), c.rgba.data()}) for (int x = 0; x < W; ++x) o.write(reinterpret_cast<const char*>(p + (static_cast<size_t>(y) * W + x) * 4), 3); }
            }
        };
        same("inteiro");
        const Xform before = s.view();
        s.setView(Xform{3.f, 0.4f, -300.f, -420.f});
        same("perto");
        s.setView(before);
        // com uma malha por cima dos ossos
        CHECK(s.beginMoving(app::Session::Moving::Net));
        s.knit(false);
        s.setFrame(4);
        s.kneader = net::Brush::Smudge; s.netReach = 60.f; s.netForce = 1.f;
        swipe(s, 200, 140, 200, 60, t);
        CHECK(s.meshed());
        s.endMoving();
        same("malha");
        s.setView(Xform{3.f, 0.4f, -300.f, -420.f});
        same("malha-perto");
        s.setView(before);
        CHECK(s.undo());
        // e com a que segue a forma do desenho
        CHECK(s.beginMoving(app::Session::Moving::Net));
        s.knit(true);
        s.generate(net::Auto);
        s.knit(false);
        CHECK(s.meshed() && s.mesh().web);
        swipe(s, 200, 140, 200, 60, t);
        s.endMoving();
        same("malha-automatica");
        s.setView(Xform{3.f, 0.4f, -300.f, -420.f});
        same("malha-automatica-perto");
        s.setView(before);
        CHECK(s.undo() && s.undo());
        // desenhar: dobrado não se desenha; o primeiro toque mostra-o em repouso, o segundo desenha
        s.setFrame(8);
        const auto strokes = [&] { size_t n = 0; for (const auto& d : s.document().drawings) n += d.second.strokes.size(); return n; };
        const size_t had = strokes();
        CHECK(s.posed());
        swipe(s, 100, 260, 380, 260, t);
        CHECK(strokes() == had && s.takeRefused() && !s.posed());
        CHECK(compare(averaged(out.shot(R, s), W, H), averaged(flat, W, H)).mean < 0.5);
        swipe(s, 100, 260, 380, 260, t);
        CHECK(strokes() == had + 1);
        s.setFrame(4);
        CHECK(s.posed());
        s.setFrame(8);
        s.unrest();
        CHECK(s.posed());
        same("com-traco-novo");
        for (int i = 0; i < 3; ++i) CHECK(s.undo());  // o traço, o desenho novo desse frame e a pose
        CHECK(s.document().layers[static_cast<size_t>(s.layer())].bones[0].move.keys.size() == 1);
        for (int i = 0; i < 3; ++i) CHECK(s.redo());
        CHECK(s.rig()[0].move.keys.size() == 2);
        CHECK(s.duplicateLayer(s.layer(), false) && s.rig().size() == 2);
    }

    // ---- o aspeto das camadas: cada modo, a máscara de corte, os quadradinhos e o brilho, iguais na GPU e na CPU ----
    {
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        s.brush = "caneta-b"; s.width = 70; s.color = 0xFFC07030u;
        swipe(s, 60, 90, 420, 110, t);
        s.color = 0xFF3060A0u;
        swipe(s, 60, 200, 420, 210, t);
        CHECK(s.addLayer());
        s.color = 0xFF50B070u; s.opacity = 0.7f;
        swipe(s, 150, 40, 170, 280, t);
        s.color = 0xFFE0D040u; s.opacity = 1.f;
        swipe(s, 300, 40, 320, 280, t);
        const int top = s.layer();
        const auto same = [&](const char* what, bool export_) {
            s.render();
            Image g;
            if (export_) {
                gpu::Renderer F;
                CHECK(F.init(gpu::Msaa{}) && F.film(s, s.frame(), s.seen(), W, H, &g));
                F.release();
            } else g = out.shot(R, s);
            const cover::Picture c = cover::paint(cover::sceneAt(s, s.frame(), s.seen(), W, H));
            const Diff d = compare(g, c.rgba);
            if (d.mean > 1.5) {
                std::printf("aspeto, %s: diferença média %.2f\n", what, d.mean);
                if (argc > 1) for (const auto& [n, q] : {std::pair<const char*, const Image&>{"difg", g}, {"difc", c.rgba}}) { std::ofstream f(std::string(argv[1]) + n + ".ppm", std::ios::binary); f << "P6 " << W << " " << H << " 255\n"; for (size_t i = 0; i < q.size(); i += 4) f.write(reinterpret_cast<const char*>(&q[i]), 3); }
            }
            CHECK(d.mean <= 1.5);
            CHECK(!gpu::Renderer::failed());
            return g;
        };
        Image before = same("normal", false);
        style::Style y;
        for (int m = 1; m < style::kModes; ++m) {
            y = {};
            y.mode = m;
            s.styleLayer(top, y);
            const Image now = same(style::kNames[m], false);
            CHECK(now != before);
            before = now;
        }
        same("a exportar", true);
        for (const int what : {0, 1, 2, 3, 4}) {
            y = {};
            y.clip = what == 0 || what == 3; y.pixel = what == 1 || what == 3 ? 14 : 1; y.glow = what == 2 || what >= 3; y.size = 30; y.color = 0xFFFF2080u;
            y.mode = what == 4 ? style::Multiply : 0;
            s.styleLayer(top, y);
            const char* const names[5] = {"máscara", "quadradinhos", "brilho", "tudo", "brilho a multiplicar"};
            before = same(names[what], false);
            same(names[what], true);
            if (argc > 1) { std::ofstream f(std::string(argv[1]) + "aspeto" + std::to_string(what) + ".ppm", std::ios::binary); f << "P6 " << W << " " << H << " 255\n"; for (size_t i = 0; i < before.size(); i += 4) f.write(reinterpret_cast<const char*>(&before[i]), 3); }
        }
        // a desenhar vê-se o mesmo que depois de largar
        y = {}; y.pixel = 10; y.glow = true; y.mode = style::Multiply;
        s.styleLayer(top, y);
        s.color = 0xFF802020u;
        s.pointer(app::Down, 1, 100, 60, 1.f, t += 16);
        for (int i = 1; i <= 20; ++i) s.pointer(app::Move, 1, 100.f + 12.f * static_cast<float>(i), 60.f + 8.f * static_cast<float>(i), 1.f, t += 16);
        s.render();
        const Image live = out.shot(R, s);
        s.pointer(app::Up, 1, 340, 220, 1.f, t += 16);
        s.render();
        const Image let = out.shot(R, s);
        const Diff kept = compare(live, let);
        R.release();
        CHECK(R.init(gpu::Msaa{}));
        CHECK(compare(let, out.shot(R, s)).mean < 0.05);  // pintado do princípio é igual
        s.styleLayer(top, {});
        CHECK(s.undo() && s.undo());
        s.styleLayer(top, {});
        s.pointer(app::Down, 1, 100, 60, 1.f, t += 16);
        for (int i = 1; i <= 20; ++i) s.pointer(app::Move, 1, 100.f + 12.f * static_cast<float>(i), 60.f + 8.f * static_cast<float>(i), 1.f, t += 16);
        s.render();
        double own = 0;  // a ponta ainda não tinha chegado ao dedo: é o que já muda sem aspeto nenhum
        { const Image a = out.shot(R, s); s.pointer(app::Up, 1, 340, 220, 1.f, t += 16); s.render(); own = compare(a, out.shot(R, s)).mean; }
        std::printf("aspeto, a desenhar e largado: diferença média %.2f\n", kept.mean);
        CHECK(kept.mean <= own);
        // o brilho não depende do que cabe no ecrã: de perto é o mesmo, com a tinta que o faz fora da vista
        CHECK(s.undo());
        y = {}; y.glow = true; y.size = 60; y.solid = 50;
        s.styleLayer(top, y);
        {
            gpu::Renderer F;
            CHECK(F.init(gpu::Msaa{}));
            F.release();
            s.fitView();
            auto v = s.view(); const auto far = v;
            const Image all = out.shot(R, s);
            v.scale *= 10.f;  // o ecrã todo é um pedaço entre os dois traços: nenhum se vê
            const float cx = 232.f, cy = 60.f;
            float px, py;
            s.seen().apply(cx, cy, &px, &py);
            v.ox = static_cast<float>(W) / 2 - (px - far.ox) * 10.f; v.oy = static_cast<float>(H) / 2 - (py - far.oy) * 10.f;
            s.setView(v);
            s.render();
            const Image near = out.shot(R, s);
            // guardado: sem nada mudar não se volta a fazer; mudando o desenho, sai como se fosse do princípio
            const int made = R.glows;
            CHECK(out.shot(R, s) == near && R.glows == made);
            s.tool = app::Tool::Pen;
            swipe(s, 40, 200, 440, 120, t);
            s.render();
            const Image less = out.shot(R, s);
            CHECK(R.glows > made);
            { gpu::Renderer N; CHECK(N.init(gpu::Msaa{}) && compare(less, out.shot(N, s)).mean < 0.05); N.release(); }
            CHECK(s.undo());
            s.render();
            CHECK(compare(near, out.shot(R, s)).mean < 0.05);
            if (argc > 1) for (const auto& [n, q] : {std::pair<const char*, const Image&>{"longe", all}, {"perto", near}}) { std::ofstream f(std::string(argv[1]) + n + ".ppm", std::ios::binary); f << "P6 " << W << " " << H << " 255\n"; for (size_t i = 0; i < q.size(); i += 4) f.write(reinterpret_cast<const char*>(&q[i]), 3); }
            int worst = 0, lit = 0;
            for (int y = 8; y < 140; y += 16) for (int x = 8; x < W; x += 16) {
                float u, w;
                s.seen().invert(static_cast<float>(x), static_cast<float>(y), &u, &w);
                const int i = static_cast<int>(px + (static_cast<float>(x) - W / 2.f) / 10.f), j = static_cast<int>(py + (static_cast<float>(y) - H / 2.f) / 10.f);
                if (i < 1 || j < 1 || i >= W - 1 || j >= H - 1) continue;
                const uint8_t* a = &near[(static_cast<size_t>(y) * W + static_cast<size_t>(x)) * 4]; const uint8_t* b = &all[(static_cast<size_t>(j) * W + static_cast<size_t>(i)) * 4];
                worst = std::max(worst, std::abs(a[2] - b[2])); lit += a[2] < 250;
            }
            std::printf("brilho de perto: pior %d, com luz %d\n", worst, lit);
            CHECK(worst <= 12 && lit > 100);
        }
    }

    // ---- o filme do modo Studio: duas animações, uma por cima, rodada, mais pequena, meio transparente e a sair do quadro ----
    {
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        s.brush = "caneta-b"; s.width = 40; s.color = 0xFF2040C0u;
        swipe(s, 60, 80, 420, 100, t);
        CHECK(s.addLayer());
        swipe(s, 60, 200, 420, 220, t);
        const int64_t second = s.newAnimation();
        CHECK(second > 0 && s.openAnimation(second));
        s.color = 0xFF20A040u;
        swipe(s, 40, 160, 440, 160, t);
        s.color = 0xFF000000u;
        swipe(s, 240, 40, 240, 280, t);
        film::Reel reel;
        reel.open(s);
        CHECK(reel.add(s, second));
        if (reel.onMain()) reel.lift(s);
        reel.edit(s, [&](film::Film& f) {
            film::Piece* p = film::pieceOf(f, reel.chosen);
            if (!p) return false;
            p->start = 0; p->opacity = 60;
            p->base.dx = 150; p->base.dy = 40; p->base.scale = 0.7f; p->base.angle = 0.6f;
            return true;
        });
        Xform view; view.scale = 0.8f; view.ox = 40; view.oy = 30;
        const film::Scene now = reel.scene(s, 0, view);
        CHECK(now.parts.size() == 2);
        s.render();
        R.draw(s, now, {}, out.fbo, false);
        Image g(static_cast<size_t>(W) * H * 4), c(g.size(), 255);
        glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, g.data());
        for (size_t i = 0; i < c.size(); i += 4) for (size_t k = 0; k < 3; ++k) c[i + k] = s.outside[k];
        cover::paintFilm(cover::shotOf(s, now), c.data(), W * 4, W, H);
        double sum = 0; int far = 0;
        for (size_t i = 0; i < c.size(); i += 4) { int m = 0; for (size_t k = 0; k < 3; ++k) m = std::max(m, std::abs(g[i + k] - c[i + k])); sum += m; far += m > 40; }
        std::printf("filme: diferença média %.2f, longe %d\n", sum / (W * H), far);
        CHECK(sum / (W * H) < 1.5 && far < W * H / 200);
        {   // para exportar: a mesma imagem, noutro pintor, com o dobro do tamanho e só o quadro do filme
            gpu::Renderer F;
            CHECK(F.init(gpu::Msaa{}));
            Xform twice; twice.scale = 2.f;
            const film::Scene big = reel.scene(s, 0, twice);
            std::vector<uint8_t> px, cpu(static_cast<size_t>(W) * H * 16, 255);
            CHECK(F.film(s, big, 2 * W, 2 * H, &px) && px.size() == cpu.size());
            cover::paintFilm(cover::shotOf(s, big), cpu.data(), W * 8, 2 * W, 2 * H);
            double total = 0;
            for (size_t i = 0; i < px.size() && px.size() == cpu.size(); ++i) total += std::abs(px[i] - cpu[i]);
            std::printf("filme, a exportar: diferença média %.2f\n", total / static_cast<double>(px.size()));
            CHECK(total / static_cast<double>(px.size()) < 1.);
            std::vector<uint8_t> bare, none(px.size(), 0);  // e sem o papel, nos dois
            CHECK(F.film(s, big, 2 * W, 2 * H, &bare, true));
            cover::paintFilm(cover::shotOf(s, big), none.data(), W * 8, 2 * W, 2 * H);
            total = 0; int worst = 0;
            for (size_t i = 0; i < bare.size(); ++i) { total += std::abs(bare[i] - none[i]); worst = std::max(worst, std::abs(bare[i / 4 * 4 + 3] < 255 && i % 4 < 3 ? bare[i] + 255 - bare[i / 4 * 4 + 3] - px[i] : 0)); }
            CHECK(total / static_cast<double>(bare.size()) < 1. && worst <= 4);
            F.release();
        }
        for (const int turn : {0, 90, 180, 270}) {  // um vídeo por cima, rodado e transparente: igual na GPU e na CPU, no ecrã e a exportar
            clip::opener() = [turn](const std::string&) { return std::make_shared<FakeClip>(60, 320, 180, turn); };
            film::Scene v = now;
            film::Part p = v.parts.back();
            p.sheets.clear();
            p.piece = 900 + turn; p.file = 1; p.us = 500000; p.opacity = 0.8f;
            p.w = turn % 180 ? 180 : 320; p.h = turn % 180 ? 320 : 180;
            v.parts.push_back(p);
            for (const bool screen : {true, false}) {
                clip::booth(!screen).exact(p.piece, p.file, p.us);
                std::vector<uint8_t> a(static_cast<size_t>(W) * H * 4), b(a.size(), 255);
                if (screen) {
                    R.draw(s, v, {}, out.fbo, false);
                    CHECK(!R.wants() || clip::booth().working());
                    glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
                    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, a.data());
                    for (size_t i = 0; i < b.size(); i += 4) for (size_t k = 0; k < 3; ++k) b[i + k] = s.outside[k];
                } else {
                    gpu::Renderer F;
                    CHECK(F.init(gpu::Msaa{}) && F.film(s, v, W, H, &a));
                    F.release();
                }
                cover::paintFilm(cover::shotOf(s, v, !screen), b.data(), W * 4, W, H);
                double sum = 0, plain = 0; int far = 0;
                for (size_t i = 0; i < a.size(); i += 4) { int m = 0, q = 0; const float x = static_cast<float>(i / 4 % W), y = static_cast<float>(i / 4 / W); if (!screen && (x < 41 || y < 31 || x > 38 + 0.8f * v.w || y > 28 + 0.8f * v.h)) continue; for (size_t k = 0; k < 3; ++k) { m = std::max(m, std::abs(a[i + k] - b[i + k])); q = std::max(q, std::abs(a[i + k] - g[i + k])); } sum += m; plain += q; far += m > 24; }
                CHECK(sum / (W * H) < 1.5 && far < W * H / 200);
                if (screen) CHECK(plain / (W * H) > 3);  // e vê-se mesmo
                if (sum / (W * H) >= 1.5) std::printf("vídeo %d %d: %.2f, longe %d\n", turn, screen, sum / (W * H), far);
            }
        }
        {   // as passagens e os textos: iguais na GPU e na CPU, no ecrã, a exportar e sem papel
            for (const char* p : {"/system/fonts/Roboto-Regular.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"}) { font::Font f; if (f.load(p)) { text::faces().base(f); break; } }
            CHECK(text::faces().get(0) != nullptr);
            const auto same = [&](const film::Scene& v, const char* what) {
                double worst = 0;
                for (int how = 0; how < 3; ++how) {  // ecrã, papel, sem papel
                    std::vector<uint8_t> a(static_cast<size_t>(W) * H * 4), b(a.size(), how == 2 ? 0 : 255);
                    if (how == 0) {
                        R.draw(s, v, {}, out.fbo, false);
                        glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
                        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, a.data());
                        for (size_t i = 0; i < b.size(); i += 4) for (size_t k = 0; k < 3; ++k) b[i + k] = s.outside[k];
                    } else { gpu::Renderer F; CHECK(F.init(gpu::Msaa{}) && F.film(s, v, W, H, &a, how == 2)); F.release(); }
                    cover::paintFilm(cover::shotOf(s, v), b.data(), W * 4, W, H);
                    double sum = 0; int far = 0;
                    for (int y = 34; y < 28 + static_cast<int>(0.8f * v.h) - 4; ++y) for (int x = 44; x < 38 + static_cast<int>(0.8f * v.w) - 4; ++x) {
                        int m = 0; const size_t i = (static_cast<size_t>(y) * W + x) * 4;
                        for (size_t k = 0; k < 4; ++k) m = std::max(m, std::abs(a[i + k] - b[i + k]));
                        sum += m; far += m > 40;
                    }
                    worst = std::max(worst, sum / (W * H));
                    CHECK(sum / (W * H) < 1.5 && far < W * H / 200);
                }
                std::printf("%s: %.2f\n", what, worst);
            };
            film::Reel two;
            two.open(s);
            two.edit(s, [&](film::Film& f) { while (!f.lanes[0].pieces.empty()) film::remove(f, f.lanes[0].pieces[0].id); return true; });
            CHECK(two.add(s, 0));
            two.seek(two.length());
            CHECK(two.add(s, second));
            const auto& P = two.film().lanes[0].pieces;
            CHECK(P.size() == 2);
            const int64_t cut = P[1].start, last = P[1].id;
            for (int j = 1; j < film::kJoints; ++j) {
                two.edit(s, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, last); p->joint = j; p->blend = film::kRate; return true; });
                same(two.scene(s, cut - film::kRate / 5, view), film::kJointList[j].name);
            }
            {   // a câmara andada, e cada camada à sua distância
                two.edit(s, [&](film::Film& f) {
                    film::pieceOf(f, last)->joint = film::Straight;
                    motion::put(f.camera.move, 0, {40, -20, 1.5f, 0.2f, 1});
                    f.camera.move.px = 240; f.camera.move.py = 160;
                    for (film::Lane& l : f.lanes) for (film::Piece& p : l.pieces) { const pdoc::Animation* a = s.document().animation(p.source); int d = 60; if (a) for (const pdoc::Layer& y : a->layers) { p.depths[y.id] = d; d -= 90; } }
                    return true;
                });
                for (const int64_t t : {int64_t{0}, cut + film::kRate / 10}) { const film::Scene v = two.scene(s, t, view); CHECK(!v.parts.empty()); for (const film::Part& p : v.parts) if (p.sheets.size() > 1) CHECK(p.sheets[0].view != p.sheets[1].view); same(v, "câmara"); }
                two.undo(s);
            }
            two.edit(s, [&](film::Film& f) { film::pieceOf(f, last)->joint = film::Melt; return true; });
            {   // a meio de dissolver, onde os dois estão pintados não se vê o papel
                film::Scene v = two.scene(s, cut, view);
                CHECK(v.parts.size() == 2 && v.parts[1].mixed && !v.parts[0].mixed);
                v.parts[1].sheets = v.parts[0].sheets;
                v.parts[1].frame = v.parts[0].frame;
                std::vector<uint8_t> a, one;
                gpu::Renderer F;
                CHECK(F.init(gpu::Msaa{}) && F.film(s, v, W, H, &a));
                v.parts.pop_back(); v.parts[0].opacity = 1.f;
                CHECK(F.film(s, v, W, H, &one));
                int m = 0;
                for (size_t i = 0; i < a.size(); ++i) m = std::max(m, std::abs(a[i] - one[i]));
                CHECK(m <= 3);
                F.release();
            }
            film::Scene v = now;
            film::Part t;
            t.piece = 5000; t.written = true; t.words = "Olá, Ação! Este texto dá a volta"; t.frame = view; t.look.rgb = 0xE02020u;
            v.parts.push_back(t);
            same(v, "texto");
            Xform big = Xform::around(static_cast<float>(W) / 2, static_cast<float>(H) / 2, 2.3f, 0.4f);
            v.parts.back().frame = big.after(view); v.parts.back().look = {0xFFFFFFu, 1, true, false}; v.parts.back().opacity = 0.7f;
            same(v, "texto grande, com contorno");
            v.parts.back().letters = 5;
            same(v, "letra a letra");
            v.parts.back().words = "";
            same(v, "vazio");
            {   // a cor: cada filtro, cada ajuste, e dois com cor a dissolverem-se
                film::Scene c = now;
                CHECK(!c.parts.empty());
                for (int l = 1; l < grade::kLookCount; ++l) { for (film::Part& p : c.parts) { p.grade = {}; p.grade.look = l; p.grade.strength = 60 + 40 * (l % 2); p.seed = static_cast<uint32_t>(l); } same(c, grade::kLooks[l].name); }
                for (int k = 0; k < grade::kKnobs; ++k) for (const int by : {-80, 80}) if (by > 0 || !grade::oneWay(k)) { for (film::Part& p : c.parts) { p.grade = {}; p.grade.v[static_cast<size_t>(k)] = by; } same(c, grade::kKnobNames[k]); }
                film::Scene d = two.scene(s, cut, view);
                CHECK(d.parts.size() == 2 && d.parts[1].mixed);
                d.parts[0].grade.look = 5; d.parts[1].grade.v[grade::Warm] = 70;
                same(d, "cor a dissolver");
                for (film::Part& p : d.parts) p.effects = fx::liveOf({fx::fresh(0), fx::fresh(13), fx::fresh(20)}, 0.7, 0.f);  // a cor e três efeitos em fila
                same(d, "efeitos a dissolver");
                for (film::Part& p : c.parts) { p.grade = {}; p.effects = fx::liveOf({fx::fresh(30)}, 0.7, 0.f); }
                same(c, "um efeito");
            }
            {   // recortar, máscaras, curvas, modos de mistura e uma camada de ajuste
                const int64_t top = two.film().lanes[0].pieces[0].id;
                two.edit(s, [&](film::Film& f) { film::Piece p = *film::pieceOf(f, top); p.id = 9001; p.start = 0; p.base = {30, 20, 0.7f, 0.2f, 1}; f.lanes.insert(f.lanes.begin() + 1, film::Lane{}); return film::insert(f, 1, p); });
                const auto with = [&](const char* what, const std::function<void(film::Piece&)>& how) { two.edit(s, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, 9001); p->crop = {}; p->mask = {}; p->grade = {}; p->effects.clear(); p->mode = 0; how(*p); return true; }); same(two.scene(s, film::kRate / 10, view), what); };
                with("recortar", [](film::Piece& p) { p.crop = {0.2f, 0.1f, 0.3f, 0.25f}; });
                for (int m = 1; m < film::kMasks; ++m) with(film::kMaskNames[m], [m](film::Piece& p) { p.mask.shape = m; p.mask.soft = m % 2 ? 0 : 50; p.mask.out = m % 3 == 0; p.mask.w = 0.4f; p.mask.angle = 0.3f; });
                for (int m = 1; m < style::kModes; ++m) with(style::kNames[m], [m](film::Piece& p) { p.mode = m; p.opacity = 80; });
                with("curvas", [](film::Piece& p) { p.grade.curves[0] = {{0, 20}, {90, 60}, {180, 220}, {255, 240}}; p.grade.curves[3] = {{0, 80}, {255, 160}}; });
                with("tudo junto", [](film::Piece& p) { p.mode = style::Screen; p.crop.l = 0.2f; p.mask.shape = 3; p.effects = {fx::fresh(30)}; p.grade.look = 5; });
                two.edit(s, [&](film::Film& f) {
                    film::Piece p; p.id = 9002; p.kind = film::Coat; p.length = film::kRate; p.opacity = 70; p.grade.look = 8; p.effects = {fx::fresh(20), fx::fresh(3)}; p.mask.shape = 3; p.mask.soft = 30;
                    f.lanes.insert(f.lanes.begin() + 2, film::Lane{});
                    CHECK(!film::insert(f, 0, p));
                    return film::insert(f, 2, p);
                });
                { const film::Scene all = two.scene(s, film::kRate / 10, view); CHECK(std::count_if(all.parts.begin(), all.parts.end(), [](const film::Part& p) { return p.coat; }) == 1); }
                same(two.scene(s, film::kRate / 10, view), "camada de ajuste");
                two.undo(s);
                two.edit(s, [&](film::Film& f) { return film::remove(f, 9001); });
            }
            {   // um cenário 3D: por trás dos desenhos, visto de lado, com a câmara e com transparência
                std::vector<uint8_t> glb;
                gltf::base64(world_case::kGlb, std::strlen(world_case::kGlb), &glb);
                film::Reel three;
                three.open(s);
                CHECK(three.add(s, "cena", glb, scenery::open(glb).ready));
                const int64_t id = three.chosen;
                same(three.scene(s, film::kRate / 3, view), "cenário 3D");
                three.edit(s, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, id); p->turn = 0.5f; p->tilt = -0.2f; p->base = {60, 30, 1.4f, 0.3f, 0.6f}; f.camera.base = {-40, 20, 1.3f, 0.1f, 1}; return true; });
                same(three.scene(s, film::kRate / 2, view), "cenário 3D com a câmara");
                three.edit(s, [&](film::Film& f) { film::pieceOf(f, id)->flip = true; return true; });
                same(three.scene(s, film::kRate / 2, view), "cenário 3D ao espelho");
                {   // um desenho dentro do cenário
                    const std::vector<uint8_t> was = film::encode(three.film());
                    const auto far = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) { double n = 0; for (size_t i = 0; i < a.size(); ++i) n += std::abs(a[i] - b[i]); return n / static_cast<double>(std::max<size_t>(1, a.size())); };
                    const auto set = [&](bool in, int32_t depth, float turn) {
                        three.edit(s, [&](film::Film& f) {
                            f.camera.base = {};
                            film::Piece* p = film::pieceOf(f, id); p->flip = false; p->base = {}; p->turn = 0.5f + turn; p->tilt = -0.2f;
                            for (film::Lane& l : f.lanes) for (film::Piece& q : l.pieces) if (q.source == s.document().number && q.kind != film::World) { q.depth = depth; q.seat = {}; if (in) { q.seat.on = true; q.seat.world = id; q.seat.turn = 0.5f; q.seat.tilt = -0.2f; } }
                            return true;
                        });
                        return three.scene(s, 0, view);
                    };
                    std::vector<uint8_t> out0, front, back, round;
                    gpu::Renderer F;
                    CHECK(F.init(gpu::Msaa{}));
                    CHECK(F.film(s, set(false, 0, 0), W, H, &out0) && F.film(s, set(true, -100, 0), W, H, &front) && F.film(s, set(true, 100, 0), W, H, &back) && F.film(s, set(true, 0, 0.6f), W, H, &round));
                    std::printf("dentro do cenário: à frente %.2f, ao fundo %.2f, de lado %.2f\n", far(out0, front), far(out0, back), far(out0, round));
                    CHECK(far(out0, back) > far(out0, front) && far(out0, round) > 1.);
                    F.release();
                    same(set(true, -100, 0), "dentro do cenário, à frente");
                    same(set(true, 100, 0), "dentro do cenário, ao fundo");
                    same(set(true, 0, 0.6f), "dentro do cenário, de lado");
                    three.edit(s, [&](film::Film& f) { f.camera.base = {-40, 20, 1.3f, 0.1f, 1}; return true; });
                    same(three.scene(s, 0, view), "dentro do cenário, com a câmara");
                    while (film::encode(three.film()) != was && three.undo(s)) {}
                    CHECK(film::encode(three.film()) == was);
                }
                {   // no Desenho, o 3D está por trás da folha, exatamente onde o filme o mostra
                    three.edit(s, [&](film::Film& f) {
                        film::Piece* p = film::pieceOf(f, id); p->flip = false;
                        for (film::Lane& l : f.lanes) for (film::Piece& q : l.pieces) if (q.source == s.document().number && q.kind != film::World) { q.base = {25, -15, 0.8f, 0.2f, 1}; q.flip = true; }
                        return true;
                    });
                    const auto far = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) { double n = 0; for (size_t i = 0; i < a.size(); ++i) n += std::abs(a[i] - b[i]); return n / static_cast<double>(std::max<size_t>(1, a.size())); };
                    std::vector<uint8_t> with, bare, film, alone;
                    CHECK(R.screen(s, &with));
                    // o filme visto pela folha: a vista dela, desfeito o sítio onde o pedaço está
                    film::Scene v = s.backdrop.at(s.document(), s.field(), s.fps(), s.frame(), s.seen());
                    CHECK(v.parts.size() == 1 && v.parts[0].world >= 0);
                    film::Scene all;
                    for (const film::Lane& l : three.film().lanes) for (const film::Piece& q : l.pieces) if (q.source == s.document().number && q.kind != film::World)
                        all = three.scene(s, q.start + sound::atFrame(s.frame(), s.fps()), Xform{});
                    bool met = false;
                    for (const film::Part& p : all.parts) if (const film::Piece* of = three.piece(p.piece); of && of->source == s.document().number) for (const film::Sheet& q : p.sheets) {  // o caminho do filme para o ecrã tem de pôr a folha onde ela está
                        const Xform back = v.view.after(q.base);
                        met = true;
                        for (const float x : {0.f, 300.f}) for (const float y : {0.f, 200.f}) {
                            float ax, ay, bx, by; back.apply(x, y, &ax, &ay); s.seen().apply(x, y, &bx, &by);
                            CHECK(std::hypot(ax - bx, ay - by) < 0.05f);
                        }
                    }
                    CHECK(met);
                    s.backdrop.shown = false;
                    CHECK(R.screen(s, &bare) && far(with, bare) > 1.);
                    s.backdrop.shown = true;
                    CHECK(R.film(s, s.frame(), s.seen(), s.viewportW(), s.viewportH(), &alone));  // exportar a animação sozinha não o leva
                    CHECK(far(alone, bare) < 0.01);
                    CHECK(R.screen(s, &film) && far(film, with) == 0.);
                    // enquanto se desenha não se volta a pintar o cenário
                    R.draw(s, out.fbo, false);
                    const auto from = std::chrono::steady_clock::now();
                    for (int i = 0; i < 20; ++i) R.draw(s, out.fbo, false);
                    glFinish();
                    std::printf("no Desenho com 3D: %.1f ms por imagem\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 20);
                    if (argc > 1) {
                        std::ofstream f(std::string(argv[1]) + "flip3d.ppm", std::ios::binary);
                        f << "P6 " << s.viewportW() << " " << s.viewportH() << " 255\n";
                        for (size_t i = 0; i < with.size(); i += 4) f.write(reinterpret_cast<const char*>(&with[i]), 3);
                    }
                }
                scenery::cabinet().clear();  // como quando se abre o projeto: pinta-se sem ele e avisa-se que falta
                R.draw(s, three.scene(s, 0, view), {}, out.fbo, false);
                for (int i = 0; i < 500 && !R.wants(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
                CHECK(R.wants());
                same(three.scene(s, 0, view), "cenário 3D lido do projeto");
                CHECK(!R.wants());
                while (three.undo(s)) {}
            }
            {   // PBR: bolas do baço ao polido, de plástico, de metal, com relevo e com brilho próprio; a placa e o processador fazem a mesma imagem
                auto r = std::make_shared<scenery::Ready>();
                world::Part ball;
                constexpr int kRound = 48, kTall = 32;
                for (int j = 0; j <= kTall; ++j) for (int i = 0; i <= kRound; ++i) {
                    const float a = 6.2831853f * static_cast<float>(i) / kRound, b = 3.1415927f * static_cast<float>(j) / kTall;
                    const world::Vec n{-std::cos(a) * std::sin(b), std::cos(b), std::sin(a) * std::sin(b)};
                    ball.at.push_back(n * 0.45f); ball.normal.push_back(n); ball.uv.push_back({static_cast<float>(i) / kRound * 6.f, static_cast<float>(j) / kTall * 3.f});
                }
                for (uint32_t j = 0; j < kTall; ++j) for (uint32_t i = 0; i < kRound; ++i) { const uint32_t k = j * (kRound + 1) + i, d = k + kRound + 1; for (const uint32_t q : {k, d, k + 1, k + 1, d, d + 1}) ball.index.push_back(q); }
                const auto image = [&](bool plain, const std::function<std::array<int, 3>(int, int)>& at) {
                    png::Image m; m.w = m.h = 64;
                    for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) { const auto c = at(x, y); for (const int v : c) m.rgba.push_back(static_cast<uint8_t>(v)); m.rgba.push_back(255); }
                    r->images.push_back(std::make_shared<const png::Image>(std::move(m)));
                    world::Picture p; p.plain = plain;
                    r->world.pictures.push_back(p);
                    return static_cast<int>(r->images.size()) - 1;
                };
                const int bump = image(true, [](int x, int y) { const float u = std::sin(static_cast<float>(x) * 6.2831853f / 32), w = std::sin(static_cast<float>(y) * 6.2831853f / 32), k = 1 / std::sqrt(1 + u * u + w * w); return std::array<int, 3>{static_cast<int>(127.5f + 127.f * u * k), static_cast<int>(127.5f + 127.f * w * k), static_cast<int>(127.5f + 127.f * k)}; });
                const int finish = image(true, [](int x, int) { return std::array<int, 3>{255, x < 32 ? 60 : 255, x < 32 ? 255 : 0}; });
                const int lamp = image(false, [](int, int y) { return std::array<int, 3>{y < 20 ? 255 : 0, y < 20 ? 160 : 0, 0}; });
                for (int i = 0; i < 15; ++i) {
                    world::Material m;
                    m.rough = static_cast<float>(i % 5) / 4.f;
                    m.metal = i / 5 == 1 ? 1.f : 0.f;
                    if (i < 5) m.color = {0.6f, 0.05f, 0.05f, 1}; else m.color = {1.f, 0.72f, 0.3f, 1};
                    if (i >= 10) { m.rough = 0.35f; m.metal = i == 11 ? 1.f : 0.f; }
                    if (i == 10 || i == 11) m.bump = bump;
                    if (i == 12) { m.finish = finish; m.metal = m.rough = 1.f; }
                    if (i == 13) { m.lamp = lamp; m.glow = {3, 3, 3}; }
                    if (i == 14) { m.glass = true; m.color = {0.6f, 0.8f, 1.f, 0.4f}; }
                    r->world.materials.push_back(m);
                    ball.material = i;
                    r->world.meshes.push_back(std::make_shared<const world::Mesh>(world::Mesh{"bola", {ball}}));
                    world::Node o; o.mesh = i; o.place.at = {static_cast<float>(i % 5) - 2.f, 1.f - static_cast<float>(i / 5), 0};
                    r->world.nodes.push_back(o);
                }
                r->middle = {0, 0, 0}; r->reach = 2.1f;
                scenery::Shot q; q.fw = W; q.fh = H; q.turn = -0.6f; q.tilt = 0.42f;
                gl::Worlds worlds;
                CHECK(worlds.init());
                Target t(W, H);
                CHECK(worlds.draw(1, r, q, t.tex, W, H));
                Image a(static_cast<size_t>(W) * H * 4);
                glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
                glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, a.data());
                const Image b = scenery::paint(*r, q, W, H);
                double sum = 0; int far = 0;
                for (size_t i = 0; i < a.size(); ++i) { const int d = std::abs(a[i] - b[i]); sum += d; far += d > 24; }
                std::printf("PBR: %.2f, %.3f%% longe\n", sum / static_cast<double>(a.size()), 100. * far / static_cast<double>(a.size()));
                CHECK(sum / static_cast<double>(a.size()) < 0.8 && far < static_cast<int>(a.size()) / 100);
                if (argc > 1) for (const auto& [name, px] : {std::pair<const char*, const Image&>{"pbr_gpu", a}, {"pbr_cpu", b}}) {
                    std::ofstream f(std::string(argv[1]) + name + ".ppm", std::ios::binary);
                    f << "P6 " << W << " " << H << " 255\n";
                    for (size_t i = 0; i < px.size(); i += 4) for (size_t k = 0; k < 3; ++k) f.put(static_cast<char>(px[i + k] + 255 - px[i + 3]));
                }
                worlds.release();
            }
            glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
        }
        clip::booth().clear(); clip::booth(true).clear();
        if (argc > 1) for (const auto& [name, px] : {std::pair<const char*, const Image&>{"gpu", g}, {"cpu", c}}) {
            std::ofstream f(std::string(argv[1]) + name + ".ppm", std::ios::binary);
            f << "P6 " << W << " " << H << " 255\n";
            for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
        }
    }

    {   // desenhar por cima de um vídeo: ele está por trás da folha, não se repinta a cada traço, e não vai na animação exportada sozinha
        clip::opener() = [](const std::string&) { return std::make_shared<FakeClip>(60, 320, 180); };
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        for (int i = 0; i < 9; ++i) CHECK(s.addFrame());
        s.setFrame(0);
        film::Reel reel;
        reel.open(s);
        const int64_t mine = s.document().number;
        CHECK(reel.edit(s, [&](film::Film& f) {
            film::Piece v;
            v.id = 900; v.kind = film::Video; v.source = 1; v.start = 0; v.length = 2 * film::kRate;
            v.video.w = 320; v.video.h = 180;
            film::Lane low, high;
            low.pieces.push_back(v);
            for (film::Lane& l : f.lanes) for (film::Piece& q : l.pieces) if (q.source == mine && q.kind == film::Animation) { film::Piece one = q; one.start = 0; high.pieces.assign(1, one); }
            CHECK(high.pieces.size() == 1);
            f.lanes = {low, high};
            return true;
        }));
        CHECK(s.backdrop.filmed(s.document()));
        Image bare, with, later, inked, alone;
        const auto look = [&](Image* px) { for (int i = 0; i < 400; ++i) { CHECK(R.screen(s, px)); if (!R.wants()) return; std::this_thread::sleep_for(std::chrono::milliseconds(2)); } CHECK(!"o vídeo não chegou"); };
        const auto far = [](const Image& a, const Image& b) { double n = 0; for (size_t i = 0; i < a.size(); ++i) n += std::abs(a[i] - b[i]); return n / static_cast<double>(std::max<size_t>(1, a.size())); };
        s.backdrop.shown = false;
        look(&bare);
        s.backdrop.shown = true;
        look(&with);
        CHECK(far(bare, with) > 5.);
        s.setFrame(9);  // outra imagem do vídeo
        look(&later);
        CHECK(far(with, later) > 1.);
        s.setFrame(0);
        look(&with);
        s.brush = "caneta-b"; s.width = 30; s.color = 0xFF2040C0u;
        s.pointer(app::Down, 1, 60, 160, 1.f, t += 400);
        for (int i = 1; i < 30; ++i) {
            s.pointer(app::Move, 1, 60.f + 12.f * static_cast<float>(i), 160, 1.f, t += 8);
            CHECK(R.screen(s, &inked));
        }
        s.pointer(app::Up, 1, 408, 160, 1.f, t += 8);
        look(&inked);
        const size_t on = (160 * static_cast<size_t>(s.viewportW()) + 240) * 4, off = (60 * static_cast<size_t>(s.viewportW()) + 240) * 4;
        CHECK(inked[on + 2] > inked[on] + 60 && std::abs(inked[off] - with[off]) <= 1);  // o traço por cima; à volta o vídeo na mesma
        CHECK(R.film(s, s.frame(), s.seen(), s.viewportW(), s.viewportH(), &alone));
        s.backdrop.shown = false;
        look(&bare);
        CHECK(far(alone, bare) < 0.01);
        clip::booth().clear();
    }
    {   // o balde numa folha com muita tinta: só se pinta a cor, e fica igual a pintar tudo do princípio
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        s.color = 0xFF206030u;
        for (int k = 0; k < 12; ++k) { s.brush = k % 3 ? "caneta-b" : "natureza.pinho"; s.width = 3.f + static_cast<float>(k); swipe(s, 20, 20.f + 24.f * static_cast<float>(k), 460, 60.f + 20.f * static_cast<float>(k), t); }
        Image kept, anew;
        const auto look = [&](const char* what, bool exact = true) {  // um traço junto depois alisa a borda à parte: aí mudam uns píxeis soltos
            s.render();
            CHECK(R.screen(s, &kept));
            gpu::Renderer clean;
            CHECK(clean.init(gpu::Msaa{}) && clean.screen(s, &anew));
            clean.release();
            const Diff d = compare(kept, anew);
            std::printf("balde guardado, %s: média %.3f, pior %d, longe %.5f\n", what, d.mean, d.worst, d.far);
            CHECK(exact ? d.worst <= 2 : d.mean < 0.1 && d.far < 0.001);
        };
        s.tool = app::Tool::Bucket;
        const auto pour = [&](float x, float y, uint32_t c) { s.color = c; s.pointer(app::Down, 1, x, y, 1.f, t += 400); s.pointer(app::Up, 1, x, y, 1.f, t += 30); };
        pour(240, 8, 0xFFE0A040u); look("primeiro");
        const int before = R.inkPaints;
        pour(300, 315, 0xFF4060E0u); look("segundo");
        pour(240, 8, 0xFF40C060u); look("outra cor");
        s.undo(); look("desfazer");
        CHECK(R.inkPaints == before);
        s.tool = app::Tool::Pen; s.brush = "caneta-b"; s.width = 9; s.color = 0xFF901030u;
        swipe(s, 40, 300, 440, 30, t); look("mais um traço", false);
        s.tool = app::Tool::Bucket;
        pour(300, 315, 0xFFF0F040u); look("por cima do traço novo", false);
        CHECK(R.inkPaints == before);
        s.undo(); s.undo(); look("sem o traço");
        s.tool = app::Tool::Eraser; s.width = 30;
        swipe(s, 40, 100, 440, 200, t); look("borracha", false);
        s.tool = app::Tool::Bucket;
        pour(240, 8, 0xFF8040C0u); look("depois da borracha", false);
        s.tool = app::Tool::Pen;
    }
    {   // pintar muito em muitos frames: a memória dos traços tem limite, e um desenho a que se volta fica igual ao que era
        app::Session s;
        open(s, true);
        int64_t t = 1000;
        s.brush = "natureza.pinho"; s.width = 3.f; s.color = 0xFF206030u;
        Image first, again;
        for (int f = 0; f < 60; ++f) {
            if (f) CHECK(s.addFrame());
            for (int k = 0; k < 2; ++k) { s.width = 2.f + static_cast<float>(k); swipe(s, 20, 40.f + 100.f * static_cast<float>(k), 460, 90.f + 100.f * static_cast<float>(k), t); }
            s.render();
            CHECK(R.screen(s, f ? &again : &first));
        }
        std::printf("60 frames muito pintados: %.0f MB de traços na GPU\n", static_cast<double>(R.inkBytes()) / 1048576.);
        CHECK(R.inkBytes() > 0 && R.inkBytes() <= (size_t{170} << 20));
        s.setFrame(0);
        s.render();
        CHECK(R.screen(s, &again) && compare(first, again).worst == 0);
    }

    CHECK(!gpu::Renderer::failed());
    R.release();
    std::printf(fails ? "%d falhas\n" : "studio_gpu_test OK\n", fails);
    return fails ? 1 : 0;
}
