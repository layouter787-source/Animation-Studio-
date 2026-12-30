// O balde com muitas espessuras, cores e pincéis: nunca passa do eixo de uma linha, não deixa papel à vista e não mexe no que está pintado
// ao lado. Sem argumentos faz tudo; com um número (0 a 5), só essa parte.
#include <cstdio>
#include <chrono>
#include <string>
#include <functional>
#include <list>
#include <map>
#include <mutex>
#include <random>
#include <thread>
#include <atomic>
#include <unistd.h>
#include "studio_dedit.hpp"
#include "studio_dfill.hpp"
#include "studio_dpaint.hpp"
#include "studio_library.hpp"
using namespace studio;
static std::atomic<int> fails{0};
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
using V=std::vector<std::pair<float,float>>;
static const int W=300,H=300;
static V dense(V p,float step=3){V o;for(size_t i=0;i+1<p.size();++i){float dx=p[i+1].first-p[i].first,dy=p[i+1].second-p[i].second;int n=std::max(1,(int)(std::hypot(dx,dy)/step));for(int k=0;k<n;++k)o.push_back({p[i].first+dx*k/n,p[i].second+dy*k/n});}o.push_back(p.back());return o;}
static V circle(float r){V p;for(int i=0;i<=200;++i){float a=6.2831853f*i/200;p.push_back({150+r*std::cos(a),150+r*std::sin(a)});}return p;}
static V square(float r){return dense({{150-r,150-r},{150+r,150-r},{150+r,150+r},{150-r,150+r},{150-r,150-r}});}
static V star(float r){V p;for(int i=0;i<=10;++i){float a=6.2831853f*i/10-1.57f,q=i%2?r*.45f:r;p.push_back({150+q*std::cos(a),150+q*std::sin(a)});}return dense(p);}
static pdoc::Stroke mk(const V&p,float w,const char*b,uint32_t c,float taper=0){pdoc::Stroke s;s.color=c;s.width=w;s.taper=taper;s.brush=b;for(size_t i=0;i<p.size();++i)s.pts.push_back({p[i].first,p[i].second,.8f,(float)i*8});return s;}
static float dist(const V&p,float x,float y){float b=1e9;for(size_t i=0;i+1<p.size();++i){float ax=p[i].first,ay=p[i].second,ex=p[i+1].first-ax,ey=p[i+1].second-ay,l=ex*ex+ey*ey,t=l>0?std::min(1.f,std::max(0.f,((x-ax)*ex+(y-ay)*ey)/l)):0;b=std::min(b,std::hypot(x-ax-ex*t,y-ay-ey*t));}return b;}
static bool in(const V&p,float x,float y){bool c=false;for(size_t i=0,j=p.size()-1;i<p.size();j=i++)if((p[i].second>y)!=(p[j].second>y)&&x<(p[j].first-p[i].first)*(y-p[i].second)/(p[j].second-p[i].second)+p[i].first)c=!c;return c;}
struct Doc{pstore::Project P;std::unique_ptr<dedit::Editor>e;int64_t d;std::string path;Doc(){static std::atomic<int> n{0};path="/tmp/studio_bucket_"+std::to_string(getpid())+"_"+std::to_string(n++)+".anp";P.create(path);e.reset(new dedit::Editor(&P));e->addLayer(0,"A",0);d=P.doc.layers[0].frames[0];}~Doc(){std::remove(path.c_str());}
 void ink(pdoc::Stroke s){e->addStroke(d,std::move(s));}
 bool fill(int x,int y,uint32_t c){return dfill::bucket(*e,P,d,W,H,x,y,c);}
 canvas::Layer show(std::function<bool(const pdoc::Stroke&,size_t)> keep){auto&v=P.doc.drawings[d].strokes;auto all=v;std::vector<pdoc::Stroke>k;for(size_t i=0;i<all.size();++i)if(keep(all[i],i))k.push_back(all[i]);v=k;canvas::Layer L(W,H);dpaint::paintDrawing(P,d,L);v=all;return L;}
 canvas::Layer inks(){return show([](const pdoc::Stroke&s,size_t){return s.fillBlob<0;});} canvas::Layer fills(){return show([](const pdoc::Stroke&s,size_t){return s.fillBlob>=0;});} canvas::Layer all(){return show([](const pdoc::Stroke&,size_t){return true;});}};
struct R{int hole=0,leak=0;float leakfar=0;int holeA=255;};
/** A distância à linha e de que lado se está: uma vez por forma, que são muitos casos. */
struct Geo { V p; std::vector<float> far; std::vector<uint8_t> in; };
static const Geo& geo(const V& p) {
    static std::mutex m;
    static std::list<Geo> kept;
    std::lock_guard<std::mutex> hold(m);
    for (const Geo& g : kept) if (g.p == p) return g;
    Geo g{p, {}, {}};
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { g.far.push_back(dist(p, static_cast<float>(x) + .5f, static_cast<float>(y) + .5f)); g.in.push_back(in(p, static_cast<float>(x) + .5f, static_cast<float>(y) + .5f)); }
    kept.push_back(std::move(g));
    return kept.back();
}
static R measure(Doc&D,const V&p,float){auto A=D.inks(),F=D.fills(),T=D.all();const Geo& q=geo(p);R r;uint8_t a[4],f[4],t[4];for(int y=0;y<H;++y)for(int x=0;x<W;++x){float d=q.far[(size_t)y*W+x];bool i=q.in[(size_t)y*W+x];A.pixel(x,y,a);F.pixel(x,y,f);T.pixel(x,y,t);if(i&&t[3]<250&&d>.9f){++r.hole;r.holeA=std::min<int>(r.holeA,t[3]);}if(!i&&f[3]>8&&d>1.2f&&f[3]*(255-a[3])/255>12){++r.leak;r.leakfar=std::max(r.leakfar,d);}}return r;}

static std::string label(const char* what, const char* brush, float w, uint32_t c) { char t[120]; std::snprintf(t, sizeof t, "%s '%s' %.1f %08X", what, brush, w, c); return t; }
static void good(const std::string& name, bool ok, R r, int hole = 0) {
    if (ok && r.hole <= hole && r.leak == 0) return;
    std::printf("FALHA %s: %s papel à vista em %d (opacidade %d), fora %d (até %.1f px)\n", name.c_str(), ok ? "" : "não pintou,", r.hole, r.holeA, r.leak, r.leakfar);
    ++fails;
}
struct Shape { const char* name; V p; };
static std::vector<Shape> figures() { return {{"círculo", circle(90)}, {"quadrado", square(85)}, {"estrela", star(120)}}; }

/** Espessuras de 0,3 a 60, cores cheias e transparentes. */
static void widths() {
    for (const Shape& s : figures()) for (const char* b : {"", "caneta-b"}) for (const float w : {.3f, .5f, 1.f, 2.f, 3.f, 5.f, 8.f, 14.f, 24.f, 40.f, 60.f})
        for (const uint32_t c : {0xFF000000u, 0xFFFFFFFFu, 0xFFFFCC00u, 0x80204080u, 0x20FF0000u}) { Doc D; D.ink(mk(s.p, w, b, c)); const bool ok = D.fill(150, 150, 0xFFFF0000u); good(label(s.name, b, w, c), ok, measure(D, s.p, w)); }
}
/** A biblioteca toda. Os que desenham ramos ou bolhas fecham espaços a sério: aí só se exige que não saia. */
static void brushes() {
    for (int i = 0; i < library::kCount; ++i) for (const float w : {4.f, 16.f}) {
        const library::Brush& b = library::kBrushes[i];
        if (b.preset.kind == 1) continue;
        Doc D; const V p = circle(90); D.ink(mk(p, w, b.preset.id, 0xFF203040u)); const bool ok = D.fill(150, 150, 0xFFFF0000u);
        const bool open = b.category == library::NATURE || b.category == library::LIGHT || b.category == library::SKY || b.category == library::SHAPES;
        good(label("biblioteca", b.preset.id, w, 0xFF203040u), ok, measure(D, p, w), open ? 1000 : 0);
    }
}
/** Mudar a cor muitas vezes: fica só a última, e o desenho não cresce. */
static void again() {
    const uint32_t tones[] = {0xFFFF0000u, 0xFF0000FFu, 0xFFFFFFFFu, 0xFF000000u, 0xFF11AA44u, 0xFFFFEE00u};
    for (const Shape& s : figures()) for (const float w : {.3f, 1.f, 3.f, 8.f, 24.f}) for (const uint32_t c : {0xFF000000u, 0xFFFF0000u, 0x80204080u}) {
        Doc D; D.ink(mk(s.p, w, "", c));
        bool ok = true;
        for (const uint32_t t : tones) ok = D.fill(150, 150, t) && ok;
        good(label("repintar", s.name, w, c), ok, measure(D, s.p, w));
        CHECK(D.P.doc.drawings[D.d].strokes.size() == 2);
        CHECK(D.e->undo());  // volta a cor de antes, inteira
        canvas::Layer F = D.fills(); uint8_t f[4]; F.pixel(150, 150, f); CHECK(f[0] == 0x11 && f[1] == 0xAA && f[2] == 0x44);
    }
    // transparente por cima não tira o que está por baixo
    { Doc D; D.ink(mk(circle(90), 3, "", 0xFF000000u)); CHECK(D.fill(150, 150, 0xFFFF0000u) && D.fill(150, 150, 0x800000FFu)); CHECK(D.P.doc.drawings[D.d].strokes.size() == 3); good("transparente", true, measure(D, circle(90), 3)); }
    // tocar em tinta grossa muda-lhe a cor; numa linha fina pinta a região ao lado
    for (const float w : {12.f, 30.f}) {
        Doc D; D.ink(mk(dense({{60, 150}, {240, 150}}), w, "", 0xFF00AA00u)); D.ink(mk(dense({{60, 60}, {240, 60}}), w, "", 0xFF00AA00u));
        CHECK(D.fill(150, 150, 0xFF0000FFu));
        const auto& v = D.P.doc.drawings[D.d].strokes;
        CHECK(v.size() == 2 && v[0].color == 0xFF0000FFu && v[1].color == 0xFF00AA00u);
        CHECK(!D.fill(150, 150, 0xFF0000FFu));
        CHECK(D.e->undo() && v[0].color == 0xFF00AA00u);
    }
    { Doc D; D.ink(mk(circle(90), 3, "", 0xFF000000u)); CHECK(D.fill(239, 150, 0xFFFF0000u)); good("em cima da linha", true, measure(D, circle(90), 3)); }
}
/** Linhas ao acaso por toda a folha; cada zona recebe a sua cor, por qualquer ordem, e nenhuma estraga outra. */
static void quilt(int from, int to) {
    for (int seed = from; seed < to; ++seed) {
        std::mt19937 rnd(static_cast<unsigned>(seed) * 7919u + 1u);
        const auto any = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rnd); };
        const float widths[] = {.3f, .6f, 1.f, 2.f, 3.f, 5.f, 9.f, 16.f};
        const char* const brush[] = {"", "caneta-b", "lapis.hb", "lapis.6b", "carvao.vinha", "giz.bastao"};
        const char* const b = brush[seed % 6];
        const float w = widths[seed % 8];
        const uint32_t ink = seed % 3 == 0 ? 0xFF000000u : seed % 3 == 1 ? 0x60305090u : 0xFFFF8800u;
        Doc D;
        std::vector<V> lines;
        for (int i = 0; i < 6; ++i) {  // curvas de um lado ao outro, a passar para fora
            const bool flat = i % 2;
            V p;
            const float at = 50.f + 80.f * static_cast<float>(i / 2) + any(-15, 15), bend = any(-22, 22), lean = any(-12, 12);
            for (int k = -4; k <= 104; ++k) { const float u = static_cast<float>(k) * 3.f, v = at + bend * std::sin(u * 0.02f) + lean * (u / 300.f - .5f); p.push_back(flat ? std::make_pair(u, v) : std::make_pair(v, u)); }
            lines.push_back(p);
            D.ink(mk(p, w, b, ink));
        }
        const auto room = [&](int x, int y) {  // de que lado de cada linha
            int code = 0;
            for (int i = 0; i < 6; ++i) { const V& p = lines[static_cast<size_t>(i)]; const float u = (i % 2 ? x : y) + .5f, v = (i % 2 ? y : x) + .5f; const size_t k = std::min(p.size() - 2, static_cast<size_t>(u / 3.f + 4.f)); const float a = i % 2 ? p[k].second : p[k].first, c = i % 2 ? p[k + 1].second : p[k + 1].first, t = u / 3.f + 4.f - static_cast<float>(k); if (v > a + (c - a) * t) code |= 1 << i; }
            return code;
        };
        std::vector<int> code(static_cast<size_t>(W) * H);
        std::vector<float> far(code.size(), 1e9f);
        std::map<int, std::pair<float, int>> spots;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const size_t i = static_cast<size_t>(y) * W + x;
            code[i] = room(x, y);
            for (int l = 0; l < 6; ++l) { const V& p = lines[static_cast<size_t>(l)]; const int k0 = static_cast<int>((l % 2 ? x : y) / 3.f + 4.f); for (int k = std::max(0, k0 - 7); k < std::min<int>(static_cast<int>(p.size()), k0 + 8); ++k) far[i] = std::min(far[i], std::hypot(p[static_cast<size_t>(k)].first - x - .5f, p[static_cast<size_t>(k)].second - y - .5f)); }
            auto& s = spots[code[i]];
            if (far[i] > s.first) s = {far[i], static_cast<int>(i)};
        }
        std::vector<std::pair<int, int>> order;
        for (const auto& s : spots) if (s.second.first > w * .5f + 5.f) order.push_back({s.first, s.second.second});
        std::shuffle(order.begin(), order.end(), rnd);
        std::map<int, uint32_t> tone;
        for (int round = 0; round < 2; ++round) for (const auto& o : order) {  // duas voltas: a segunda muda as cores
            const uint32_t c = 0xFF000000u | (static_cast<uint32_t>(rnd()) & 0xFFFFFFu);
            CHECK(D.fill(o.second % W, o.second / W, c));
            tone[o.first] = c;
        }
        CHECK(D.P.doc.drawings[D.d].strokes.size() <= 7 + order.size());  // um ou outro balde tapado pode ficar, sem se ver
        canvas::Layer F = D.fills(), T = D.all();
        int wrong = 0, paper = 0;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const size_t i = static_cast<size_t>(y) * W + x;
            uint8_t f[4], t[4];
            F.pixel(x, y, f); T.pixel(x, y, t);
            const auto want = tone.find(code[i]);
            if (want != tone.end() && far[i] > 2.f && (std::abs(f[0] - static_cast<int>(want->second >> 16 & 255)) > 3 || std::abs(f[1] - static_cast<int>(want->second >> 8 & 255)) > 3 || std::abs(f[2] - static_cast<int>(want->second & 255)) > 3 || f[3] < 252)) ++wrong;
            if (tone.size() == spots.size() && t[3] < 225) ++paper;
        }
        if (wrong || paper) { std::printf("FALHA manta %d (%s %.1f): cor errada em %d, papel em %d\n", seed, b, w, wrong, paper); ++fails; }
    }
}
/** Frestas: fecham pelas pontas; um corredor aberto não se fecha. */
static void gaps() {
    for (const float g : {1.f, 3.f, 6.f, 12.f, 20.f}) for (const float w : {.3f, 3.f, 10.f}) for (const char* b : {"", "caneta-b", "lapis.hb"}) {
        Doc D; const V p = circle(100); D.ink(mk(V(p.begin(), p.end() - std::max(1, static_cast<int>((g + w) / 3.14f))), w, b, 0xFF000000u)); const bool ok = D.fill(150, 150, 0xFFFF0000u);
        good(label("fresta", b, g, 0), ok, measure(D, p, w), 6);
    }
    // duas pontas de traços diferentes, com outra coisa a encher metade da folha
    { Doc D; D.ink(mk(dense({{20, 20}, {120, 20}, {120, 120}}), 2, "", 0xFF000000u)); D.ink(mk(dense({{115, 128}, {20, 128}, {20, 29}}), 2, "", 0xFF000000u)); D.ink(mk(dense({{0, 160}, {300, 160}}), 2, "", 0xFF000000u));
      CHECK(D.fill(70, 70, 0xFFFF0000u)); canvas::Layer F = D.fills(); uint8_t f[4]; F.pixel(200, 70, f); CHECK(f[3] == 0); F.pixel(70, 70, f); CHECK(f[3] == 255); }
    // um corredor de 14 entre duas linhas compridas: passa-se
    { Doc D; D.ink(mk(dense({{-5, 100}, {143, 100}, {143, 200}, {-5, 200}}), 2, "", 0xFF000000u)); D.ink(mk(dense({{305, 60}, {157, 60}, {157, 240}, {305, 240}}), 2, "", 0xFF000000u));
      CHECK(D.fill(150, 20, 0xFF00FF00u)); canvas::Layer F = D.fills(); uint8_t f[4]; F.pixel(150, 280, f); CHECK(f[3] == 255); F.pixel(150, 150, f); CHECK(f[3] == 255); F.pixel(50, 150, f); CHECK(f[3] == 0); }
    // uma forma pequena toda coberta por um pincel grosso com grão: pinta-se por baixo dele, sem sair
    for (const char* b : {"giz.bastao", "carvao.vinha", "lapis.6b", "carvao.po"}) for (const float w : {30.f, 44.f}) for (const int at : {135, 142, 150, 161}) {
        Doc D; const V p = circle(30); D.ink(mk(p, w, b, 0x90117733u)); const bool ok = D.fill(at, 150, 0xFFFF0000u); good(label("coberta", b, w, static_cast<uint32_t>(at)), ok, measure(D, p, w));
        if (at != 150) continue;
        Doc O; O.ink(mk(p, w, b, 0x90117733u)); CHECK(O.fill(20, 20, 0xFFFF0000u));  // e por fora também não entra
        canvas::Layer F = O.fills(); int came = 0; uint8_t f[4]; for (int y = 122; y < 179; ++y) for (int x = 122; x < 179; ++x) { F.pixel(x, y, f); came += f[3] > 0 && std::hypot(static_cast<float>(x) - 149.5f, static_cast<float>(y) - 149.5f) < 28.f; }
        if (came) { std::printf("%s: entrou em %d\n", b, came); ++fails; } }
    // uma linha solta a meio não deixa risco nenhum por baixo
    for (const float w : {.3f, 1.f, 12.f}) { Doc D; const V p = circle(100); D.ink(mk(p, 3, "", 0xFF000000u)); D.ink(mk(dense({{110, 120}, {190, 175}}), w, "", 0x30000000u)); const bool ok = D.fill(150, 100, 0xFFFF0000u); good(label("linha solta", "", w, 0), ok, measure(D, p, 3)); }
}
/** Uma folha de cinema com 300 traços: quanto demora um toque. */
static void pace() {
    Doc D; const int w = 1920, h = 1080;
    std::mt19937 rnd(3);
    for (int i = 0; i < 300; ++i) { V p; float x = static_cast<float>(rnd() % 1900), y = static_cast<float>(rnd() % 1060), a = static_cast<float>(rnd() % 628) / 100.f; for (int k = 0; k < 60; ++k) { p.push_back({x, y}); a += (static_cast<float>(rnd() % 100) - 50.f) / 250.f; x += 4 * std::cos(a); y += 4 * std::sin(a); } D.ink(mk(p, 4, "caneta-b", 0xFF000000u)); }
    const auto t = std::chrono::steady_clock::now();
    dfill::Sheet s = dfill::read(D.P, D.d, w, h);
    const auto u = std::chrono::steady_clock::now();
    FillDetail d; dfill::regionSmooth(s, 5, 5, {}, &d);
    const auto v = std::chrono::steady_clock::now();
    std::printf("1920x1080, 300 traços: ler %.0f ms, região e borda %.0f ms\n", std::chrono::duration<double, std::milli>(u - t).count(), std::chrono::duration<double, std::milli>(v - u).count());
}
/** O que o balde guarda de uma vez para a outra dá sempre o mesmo que ler a folha do princípio, seja o que for que entretanto se fez. */
static void remember() {
    std::mt19937 rnd(11);
    const char* const brushes[] = {"", "natureza.pinho", "forma.confete", "caneta-b"};
    for (int round = 0; round < 3; ++round) {
        Doc D;
        dfill::Memory M;
        const auto spot = [&] { return static_cast<float>(20 + rnd() % 260); };
        for (int k = 0; k < 40; ++k) {
            auto& all = D.P.doc.drawings[D.d].strokes;
            const uint32_t what = rnd() % 10;
            if (what < 4 || all.empty()) {
                pdoc::Stroke s = mk(dense({{spot(), spot()}, {spot(), spot()}, {spot(), spot()}}), 1.f + static_cast<float>(rnd() % 14), brushes[rnd() % 4], 0xFF000000u | (rnd() & 0xFFFFFFu));
                s.erase = rnd() % 4 == 0;
                if (rnd() % 6 == 0) { s.mode = dpaint::kGapCloser; s.brush.clear(); }
                D.ink(std::move(s));
            } else if (what < 7) dfill::bucket(*D.e, D.P, D.d, W, H, static_cast<int>(spot()), static_cast<int>(spot()), 0xFF000000u | (rnd() & 0xFFFFFFu), {}, false, {}, &M);
            else if (what == 7) D.e->undo();
            else if (what == 8) D.e->redo();
            else D.e->removeStrokes(D.d, {rnd() % all.size()});
            if (rnd() % 3 == 0) for (int i = 0; i < 3; ++i) M.follow(D.P, D.d, W, H, 0.0);  // a meio, sem acabar
            const dfill::Sheet a = dfill::read(D.P, D.d, W, H, &M), b = dfill::read(D.P, D.d, W, H);
            CHECK(a.ground.ink == b.ground.ink && a.ground.paint == b.ground.paint && a.ground.body == b.ground.body && a.ground.axis == b.ground.axis && a.ground.joins == b.ground.joins);
        }
    }
}
int main(int argc, char** argv) {
    const int part = argc > 1 ? std::atoi(argv[1]) : -1;
    if (part == 5 || part < 0) pace();
    std::vector<std::function<void()>> jobs = {widths, brushes, [] { again(); gaps(); remember(); }, [] { quilt(0, 48); }, [] { quilt(48, 96); }};
    std::vector<std::thread> crew;
    for (int i = 0; i < 5; ++i) if (part < 0 || part == i) crew.emplace_back(jobs[static_cast<size_t>(i)]);
    for (std::thread& c : crew) c.join();
    if (fails) { std::printf("%d falhas\n", fails.load()); return 1; }
    std::printf("studio_bucket_test OK\n");
}
