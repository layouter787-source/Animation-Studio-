// Comprar o Pro de ponta a ponta com uma loja e um navegador a fingir: escolher, pagar, receber a chave, ficar ativo; e tudo o que pode correr mal.
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../studio_home.hpp"

using namespace studio;
using counter::Act;
using counter::Counter;
using Stage = Counter::Stage;

namespace {
int bad = 0;
#define OK(c) do { if (!(c)) { std::printf("FALHOU linha %d: %s\n", __LINE__, #c); ++bad; } } while (0)
const std::string KEY = "ASPRO-01234567-89AB-CDEF-0123-456789ABCDEF", OLD = "ASPRO-AAAAAAAA-89AB-CDEF-0123-456789ABCDEF", GONE = "ASPRO-BBBBBBBB-89AB-CDEF-0123-456789ABCDEF";
const std::string PASS = "polar_cst_abc123";

struct Store {
    std::mutex m;
    int down = 0;  // 1 sem internet, 2 avariada
    std::string status = "open", asked, to = "https://sandbox.polar.sh/checkout/polar_c_segredo?theme=dark";
    bool ready = false, good = true;  // a chave já foi feita; a chave vale
    int looks = 0, fetches = 0, seats = 0;
    pro::Reply get(const std::string& url, const std::string& pass) {
        std::lock_guard<std::mutex> g(m);
        if (down == 1) return {};
        if (down == 2) return {500, "x", ""};
        if (url.find("/checkout-links/") != std::string::npos) { asked = url; return {307, "", to}; }
        if (url.find("/checkouts/client/polar_c_segredo") != std::string::npos) { ++looks; return {200, "{\"status\":\"" + status + "\"}", ""}; }
        if (url.find("/license-keys/") != std::string::npos) {
            ++fetches;
            if (pass != PASS) return {401, "{}", ""};
            if (!ready) return {200, "{\"items\":[]}", ""};
            const auto k = [](const std::string& key, const char* st, const char* at) { return "{\"key\":\"" + key + "\",\"status\":\"" + st + "\",\"created_at\":\"" + at + "\"}"; };
            return {200, "{\"items\":[" + k(OLD, "granted", "2026-01-01T00:00:00Z") + "," + k(KEY, "granted", "2026-12-29T00:00:00Z") + "," + k(GONE, "revoked", "2026-12-30T00:00:00Z") + "]}", ""};
        }
        return {404, "{}", ""};
    }
    pro::Reply post(const std::string& url, const std::string& body) {
        std::lock_guard<std::mutex> g(m);
        if (down == 1) return {};
        if (!good || body.find(KEY) == std::string::npos) return {404, "{\"error\":\"ResourceNotFound\"}", ""};
        if (url.find("/validate") != std::string::npos) return {200, "{\"status\":\"granted\",\"limit_activations\":3,\"expires_at\":null}", ""};
        if (url.find("/deactivate") != std::string::npos) { --seats; return {204, "", ""}; }
        ++seats;
        return {200, "{\"id\":\"lugar\"}", ""};
    }
};
struct Glass : counter::Browser {
    View v;
    ui::Box at;
    int opened = 0, backs = 0;
    bool upright = false;
    void open(const std::string& url, const ui::Box& b, uint32_t, bool up) override { v = {}; v.on = true; v.url = url; at = b; upright = up; ++opened; }
    void place(const ui::Box& b) override { at = b; }
    void shut() override { v = {}; }
    void back() override { ++backs; v.behind = false; }
    void reload() override {}
    View look() override { return v; }
};
std::string shots;
int64_t t = 1000;
void ppm(home::Home& h, int w, int tall, const char* name) {
    if (shots.empty()) return;
    std::vector<uint8_t> px(static_cast<size_t>(w) * tall * 4);
    h.draw(px.data(), w * 4);
    std::ofstream f(shots + name + ".ppm", std::ios::binary);
    f << "P6\n" << w << " " << tall << "\n255\n";
    for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
}
}  // namespace

int main(int argc, char** argv) {
    char dir[] = "/tmp/till-XXXXXX";
    OK(::mkdtemp(dir));
    const std::string root = dir;
    if (argc > 2) shots = std::string(argv[2]) + "/";

    OK(pro::hostOf("https://Sandbox.Polar.sh/checkout?x") == "sandbox.polar.sh" && pro::hostOf("https://polar.sh") == "polar.sh" && pro::hostOf("http://polar.sh/").empty() && pro::hostOf("").empty());
    OK(pro::hostOf("https://polar.sh:443/a") == "polar.sh" && pro::hostOf("https://polar.sh@mau.com/").empty());
    OK(pro::ours("polar.sh") && pro::ours("sandbox.polar.sh") && !pro::ours("notpolar.sh") && !pro::ours("polar.sh.mau.com") && !pro::ours(""));

    const int W = 1640, H = 720;
    font::Font f;
    f.load(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");
    shelf::Shelf shelf(root + "/projetos");
    home::Home h(shelf, f);
    Store s;
    Glass glass;
    pro::Keeper k;
    k.post = [&s](const std::string& u, const std::string& b) { return s.post(u, b); };
    k.open(root + "/pro.txt");
    h.density = 2.f;
    Counter& c = h.pro();
    c.licence = &k;
    c.till.get = [&s](const std::string& u, const std::string& p) { return s.get(u, p); };
    c.browser = &glass;
    bool pasted = false;
    c.paste = [&] { pasted = true; };
    h.layout(W, H);

    const auto run = [&](int64_t ms) {  // como em studio_desk.hpp
        for (const int64_t end = t + ms; t < end;) {
            t += 100;
            k.tick();
            if (const pro::News n = k.take(); n != pro::News::None) h.told(n, t);
            h.tick(t);
            for (int i = 0; i < 20000 && (k.pending() || c.till.pending()); ++i) std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
    };
    const auto tap = [&](Act a, int i = 0) {
        const ui::Box z = c.boxOf(a, i);
        if (z.w <= 0) return false;
        h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t);
        h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t += 30);
        return true;
    };
    const auto enter = [&] { const ui::Box z = h.boxOf(home::Btn::Pro); h.touch(app::Down, 1, z.x + 9, z.y + 9, t); h.touch(app::Up, 1, z.x + 9, z.y + 9, t += 30); };
    const auto apart = [&](int w, int tall) {  // nada fora do ecrã nem por cima de outra coisa
        const std::vector<counter::Zone> z = c.zones();
        for (size_t i = 0; i < z.size(); ++i) {
            const ui::Box& a = z[i].box;
            if (a.x < 0 || a.y < 0 || a.x + a.w > w + 0.5f || a.y + a.h > tall + 0.5f || a.h < 76.f * h.density / 2.f / 1.1f - 40.f) return false;
            for (size_t j = i + 1; j < z.size(); ++j) if (z[j].hit.a != Act::Clear && a.x < z[j].box.x + z[j].box.w && z[j].box.x < a.x + a.w && a.y < z[j].box.y + z[j].box.h && z[j].box.y < a.y + a.h) return false;
        }
        return true;
    };

    enter();
    OK(h.page() == home::Page::Pro && c.stage() == Stage::Offer && c.plan() == 0 && apart(W, H));
    run(700);
    ppm(h, W, H, "till_oferta");
    // a montra: anda sozinha, e um toque num frame mostra essa ferramenta
    for (int i = 0; i < showcase::kFeatures; ++i) {
        OK(tap(Act::Show, i));
        const auto look = [&] { std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4); h.draw(px.data(), W * 4); return px; };
        run(600);
        const auto a = look();
        run(300);
        OK(a != look());
        ppm(h, W, H, ("till_cena" + std::to_string(i)).c_str());
    }
    OK(h.lively());
    const auto t0 = std::chrono::steady_clock::now();
    { std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4); for (int i = 0; i < 40; ++i) { run(200); h.draw(px.data(), W * 4); } }
    const double each = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 40;
    if (!shots.empty()) std::printf("cada imagem: %.1f ms\n", each);

    // sem internet, ou com a loja avariada: diz-se, e tenta-se outra vez
    s.down = 1;
    OK(tap(Act::Buy) && c.stage() == Stage::Pay);
    h.layout(H, W);
    run(400);
    OK(c.boxOf(Act::Retry).w > 0 && glass.opened == 0 && apart(H, W));
    ppm(h, H, W, "till_semrede");
    s.down = 2;
    OK(tap(Act::Retry)); run(400);
    OK(c.boxOf(Act::Retry).w > 0);
    s.down = 0; s.to = "https://mau.com/checkout/x";  // só se abre uma página da loja
    OK(tap(Act::Retry)); run(400);
    OK(c.boxOf(Act::Retry).w > 0 && glass.opened == 0);
    s.to = "https://sandbox.polar.sh/checkout/polar_c_segredo?theme=dark";
    OK(tap(Act::Retry));
    run(400);
    ppm(h, H, W, "till_abrir");
    OK(glass.opened == 1 && glass.upright && glass.v.url == s.to && s.asked.find("theme=dark&locale=pt-PT") != std::string::npos);
    OK(glass.at.x == 0 && glass.at.y == 104 && glass.at.w == H && glass.at.h == W - 104);
    glass.v.ready = true; glass.v.load = 100;
    run(200);
    ppm(h, H, W, "till_pagina");

    // o botão de voltar: primeiro as páginas de dentro, depois sai-se
    glass.v.behind = true; run(200);
    OK(apart(H, W) && c.boxOf(Act::Behind).w > 0 && h.back() && glass.backs == 1 && c.stage() == Stage::Pay);
    run(200);
    OK(h.back() && c.stage() == Stage::Offer && !glass.v.on);
    // fechada pelo próprio telemóvel
    OK(tap(Act::Plan, 1) && c.plan() == 1 && tap(Act::Buy)); run(400);
    OK(glass.opened == 2 && s.asked.find(std::string(STUDIO_PRO_MONTH)) == 0);
    glass.v = {}; run(200);
    OK(c.stage() == Stage::Offer);

    // paga-se: o cartão falha uma vez, passa à segunda, e a chave demora um pouco
    OK(tap(Act::Plan, 0) && tap(Act::Buy)); run(400);
    s.status = "failed"; run(4000);
    OK(c.stage() == Stage::Pay && !c.till.sure());
    s.status = "confirmed"; run(4000);
    OK(c.till.sure() && !c.till.paid() && c.stage() == Stage::Pay);
    s.status = "succeeded"; run(4000);
    OK(c.till.paid() && !pro::on());
    glass.v.ready = true; glass.v.load = 100; run(200);
    ppm(h, H, W, "till_pago");
    glass.v.url = "https://banco.com/?customer_session_token=" + PASS; run(2000);
    OK(s.fetches == 0);  // o passe só conta se vier da loja
    glass.v.url = "https://sandbox.polar.sh/checkout/polar_c_segredo/confirmation?customer_session_token=" + PASS + "&x=1"; run(4000);
    OK(s.fetches > 0 && c.stage() == Stage::Pay && !pro::on());
    s.ready = true; for (int i = 0; i < 40 && !pro::on(); ++i) run(100);
    run(200);
    h.layout(W, H);
    OK(pro::on() && c.stage() == Stage::Mine && !glass.v.on && k.licence().key == KEY && s.seats == 1 && apart(W, H));  // a última chave que vale, e um só lugar
    ppm(h, W, H, "till_festa");
    run(900);
    ppm(h, W, H, "till_tens");
    OK(tap(Act::Peek)); ppm(h, W, H, "till_chave_a_vista");

    // as compras, dentro da app
    OK(tap(Act::Manage) && c.stage() == Stage::Desk && glass.v.url == STUDIO_PRO_PORTAL);
    run(200);
    OK(tap(Act::Shut) && c.stage() == Stage::Mine);

    // retirar: a chave fica à mão, e volta-se a ativar
    OK(tap(Act::Release)); run(400);
    OK(!pro::on() && c.stage() == Stage::Key && c.key() == KEY && s.seats == 0);
    OK(tap(Act::Activate)); run(600);
    OK(pro::on() && c.stage() == Stage::Mine);
    OK(tap(Act::Done) && h.page() == home::Page::Projects);
    k.release(); run(400);
    OK(!pro::on());

    // a chave também se apanha do texto da página
    enter();
    OK(c.stage() == Stage::Offer && tap(Act::Buy)); run(400);
    glass.v.text = KEY; run(800);
    OK(pro::on() && c.stage() == Stage::Mine);
    k.release(); run(400);

    // pagou e fechou antes de a chave chegar
    s.status = "succeeded"; s.ready = false;
    enter();
    c.open();
    OK(tap(Act::Buy)); run(4000);
    OK(c.till.paid() && tap(Act::Shut) && c.stage() == Stage::Key && !c.note().empty() && !pro::on());

    // escrever ou colar uma chave
    OK(h.back() && c.stage() == Stage::Offer && tap(Act::HaveKey) && c.stage() == Stage::Key);
    c.open(); tap(Act::HaveKey);
    OK(tap(Act::Paste) && pasted);
    c.pasted("ola"); OK(!c.note().empty() && apart(W, H));
    ppm(h, W, H, "till_chave_erro");
    OK(tap(Act::Key) && h.typing());
    h.typing()->receive("ASPRO-0123", 10, false);
    ppm(h, W, H, "till_escrever");
    h.endTyping();
    OK(!h.typing() && !c.note().empty() && !pro::on());
    s.good = false;
    c.pasted("chave: " + KEY); run(400);
    OK(!pro::on() && c.stage() == Stage::Key && !c.note().empty() && c.key() == KEY);
    s.good = true;
    OK(tap(Act::Activate));
    ppm(h, W, H, "till_ativar");
    run(500);
    OK(pro::on() && c.stage() == Stage::Mine);
    k.release(); run(400);

    // a versão para a Google Play: só a chave
    c.browser = nullptr;
    c.open();
    OK(c.stage() == Stage::Key && c.boxOf(Act::Buy).w <= 0 && h.back() && h.page() == home::Page::Projects);
    enter();
    c.pasted(KEY); run(500);
    OK(c.stage() == Stage::Mine && c.boxOf(Act::Manage).w <= 0 && apart(W, H));
    // outros ecrãs: pequeno e tablet
    for (const auto& z : {std::make_pair(1280, 720), std::make_pair(2560, 1600), std::make_pair(2400, 1080)}) {
        h.density = z.first == 2400 ? 2.75f : 2.f;
        h.layout(z.first, z.second);
        OK(apart(z.first, z.second));
        k.release(); run(300);
        OK(apart(z.first, z.second));
        c.browser = &glass; c.open();
        OK(c.stage() == Stage::Offer && apart(z.first, z.second));
        if (z.first == 1280) ppm(h, 1280, 720, "till_pequeno");
        c.pasted(KEY); tap(Act::HaveKey); c.pasted(KEY); run(400);
        OK(pro::on());
    }
    std::printf(bad ? "%d falhas\n" : "OK\n", bad);
    return bad ? 1 : 0;
}
