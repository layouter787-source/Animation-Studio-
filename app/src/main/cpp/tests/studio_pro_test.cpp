// A licença Pro: chaves boas e más, sem internet, canceladas, acabadas, cheias; guardar, confirmar de tempos a tempos, e a página dela.
#include <sys/stat.h>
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

namespace {
int bad = 0;
#define OK(c) do { if (!(c)) { std::printf("FALHOU linha %d: %s\n", __LINE__, #c); ++bad; } } while (0)

const std::string KEY = "ASPRO-01234567-89AB-CDEF-0123-456789ABCDEF", OTHER = "ASPRO-AAAAAAAA-89AB-CDEF-0123-456789ABCDEF";

/** Uma loja a fingir, com as respostas da Polar. */
struct Store {
    std::mutex m;
    std::string status = "granted", ends = "null";
    int most = 3, down = 0;  // down: 1 sem internet, 2 a loja avariada, 3 uma página qualquer em vez da loja (wi-fi de hotel)
    int asked = 0, taken = 0;
    std::vector<std::string> seats;
    pro::Reply answer(const std::string& url, const std::string& body) {
        std::lock_guard<std::mutex> g(m);
        ++asked;
        if (down == 1) return {};
        if (down == 2) return {503, "oops"};
        if (down == 3) return {200, "<html>entra no wi-fi</html>"};
        const pro::Reply none{404, "{\"error\":\"ResourceNotFound\",\"detail\":\"Not found\"}"};
        json::Value v;
        if (!json::Parser(body.data(), body.size()).parse(&v) || v["organization_id"].str() != STUDIO_PRO_ORG || v["key"].str() != KEY) return none;
        const std::string seat = v["activation_id"].str();
        const bool here = std::find(seats.begin(), seats.end(), seat) != seats.end();
        if (url.find("/validate") != std::string::npos) {
            if (!seat.empty() && !here) return none;
            return {200, "{\"id\":\"x\",\"status\":\"" + status + "\",\"limit_activations\":" + (most ? std::to_string(most) : "null") + ",\"expires_at\":" + ends + "}"};
        }
        if (url.find("/deactivate") != std::string::npos) { if (!here) return none; seats.erase(std::find(seats.begin(), seats.end(), seat)); return {204, ""}; }
        if (static_cast<int>(seats.size()) >= most) return {403, "{\"error\":\"NotPermitted\",\"detail\":\"License key activation limit already reached\"}"};
        seats.push_back("lugar" + std::to_string(++taken));
        return {200, "{\"id\":\"" + seats.back() + "\",\"license_key\":{}}"};
    }
};
int64_t now = 1800000000;
constexpr int64_t kDay = 86400;

pro::News run(pro::Keeper& k) { for (int i = 0; i < 2000; ++i) { k.tick(); if (!k.working()) break; std::this_thread::sleep_for(std::chrono::milliseconds(1)); } return k.take(); }
pro::News put(pro::Keeper& k, const std::string& key) { k.activate(key); return run(k); }
std::unique_ptr<pro::Keeper> keeper(Store& s, const std::string& path) {
    auto k = std::make_unique<pro::Keeper>();
    k->post = [&s](const std::string& u, const std::string& b) { return s.answer(u, b); };
    k->clock = [] { return now; };
    k->open(path);
    return k;
}
void ppm(home::Home& h, int w, int t, const std::string& name) {
    if (name.empty()) return;
    std::vector<uint8_t> px(static_cast<size_t>(w) * t * 4);
    h.draw(px.data(), w * 4);
    std::ofstream f(name, std::ios::binary);
    f << "P6\n" << w << " " << t << "\n255\n";
    for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
}
}  // namespace

int main(int argc, char** argv) {
    char dir[] = "/tmp/pro-XXXXXX";
    OK(::mkdtemp(dir));
    const std::string root = dir, file = root + "/pro.txt";

    // apanhar a chave de um texto
    OK(pro::keyIn("  a tua chave: aspro-01234567-89ab-cdef-0123-456789abcdef\n obrigado") == KEY && pro::keyIn(KEY) == KEY);
    OK(pro::keyIn("").empty() && pro::keyIn("ASPRO-").empty() && pro::keyIn(KEY.substr(0, KEY.size() - 1)).empty() && pro::keyIn(KEY + "9").empty());
    OK(pro::keyIn("ASPRO-0123456Z-89AB-CDEF-0123-456789ABCDEF").empty() && pro::keyIn("ASPRO-ASPRO-" + KEY) == KEY);
    OK(pro::when("1970-01-02T00:00:00Z") == kDay && pro::when("2026-12-29T09:46:42.893Z") == 1798537602 && pro::when("") == 0);

    Store s;
    {   // ativar: confirma-se primeiro, e só depois se ocupa um lugar; outra vez no mesmo telemóvel não gasta outro
        auto k = keeper(s, file);
        OK(!pro::on() && put(*k, "disparate") == pro::News::Unknown && s.asked == 0);
        OK(put(*k, OTHER) == pro::News::Unknown && !pro::on() && s.taken == 0 && k->licence().key.empty());
        OK(put(*k, KEY) == pro::News::On && pro::on() && s.taken == 1 && k->licence().seat == "lugar1");
        OK(put(*k, KEY) == pro::News::On && s.taken == 1);
        OK(put(*k, OTHER) == pro::News::Unknown && pro::on() && k->licence().key == KEY);  // uma chave má não estraga a boa
    }
    {   // fecha-se e abre-se: vale logo, sem internet, e não se pergunta antes de tempo
        s.down = 1; s.asked = 0;
        auto k = keeper(s, file);
        OK(pro::on() && run(*k) == pro::News::None && s.asked == 0);
        now += 4 * kDay;
        OK(run(*k) == pro::News::None && pro::on() && s.asked == 1);
        OK(run(*k) == pro::News::None && s.asked == 1);  // não se insiste a cada volta
        for (const int how : {2, 3}) { s.down = how; now += kDay; OK(run(*k) == pro::News::None && pro::on()); }  // só a loja a pode dar por má
        now += 23 * kDay;
        OK((run(*k), pro::on()));
        now += 2 * kDay;
        OK((run(*k), !pro::on()) && k->stale());  // trinta dias sem confirmar
        s.down = 0; now += kDay;
        OK(run(*k) == pro::News::None && pro::on() && !k->stale() && s.taken == 1);
    }
    {   // cancelada, e devolvida
        auto k = keeper(s, file);
        s.status = "revoked"; now += 4 * kDay;
        OK(run(*k) == pro::News::Revoked && !pro::on());
        auto again = keeper(s, file);
        OK(!pro::on() && put(*again, KEY) == pro::News::Revoked && !pro::on());
        s.status = "granted";
        OK(put(*again, KEY) == pro::News::On && pro::on() && s.taken == 1);
    }
    {   // o lugar foi libertado noutro sítio: deixa de valer, e ativa-se de novo
        auto k = keeper(s, file);
        s.seats.clear(); now += 4 * kDay;
        OK(run(*k) == pro::News::Unknown && !pro::on());
        OK(put(*k, KEY) == pro::News::On && s.taken == 2);
    }
    {   // com data para acabar: acaba sozinha, mesmo sem internet
        auto k = keeper(s, file);
        s.ends = "\"2099-01-01T00:00:00Z\"";
        OK(put(*k, KEY) == pro::News::On && k->licence().until > now);
        const int64_t was = now;
        s.down = 1; now = k->licence().until;
        OK((k->tick(), !pro::on()) && !k->stale());
        run(*k);
        now = was; s.down = 0; s.ends = "\"2020-01-01T00:00:00Z\"";
        OK(put(*k, KEY) == pro::News::Expired && !pro::on());
        s.ends = "null";
        OK(put(*k, KEY) == pro::News::On && s.taken == 2);
    }
    {   // retirar deste telemóvel: sem internet não se finge; depois o lugar fica livre
        auto k = keeper(s, file);
        s.down = 1; k->release();
        OK(run(*k) == pro::News::NoNet && pro::on());
        s.down = 0; k->release();
        OK(run(*k) == pro::News::Off && !pro::on() && s.seats.empty() && ::access(file.c_str(), F_OK) != 0);
        s.seats = {"a", "b", "c"};
        OK(put(*k, KEY) == pro::News::Full && !pro::on());
        s.seats.clear(); s.down = 1;
        OK(put(*k, KEY) == pro::News::NoNet && !pro::on());
        s.down = 2;
        OK(put(*k, KEY) == pro::News::Later && !pro::on());
        s.down = 0; s.most = 0;  // uma chave sem limite de telemóveis não ocupa lugares
        OK(put(*k, KEY) == pro::News::On && pro::on() && k->licence().seat.empty());
        k->release();
        OK(run(*k) == pro::News::Off);
        s.most = 3;
    }
    {   // um ficheiro estragado não dá o Pro nem rebenta
        std::ofstream(file) << "lixo lixo";
        auto k = keeper(s, file);
        OK(!pro::on() && k->licence().key.empty());
        std::remove(file.c_str());
    }

    // a página
    const int W = 1640, H = 720;
    font::Font f;
    if (argc > 1) f.load(argv[1]); else f.load("/system/fonts/Roboto-Regular.ttf");
    const std::string shots = argc > 2 ? std::string(argv[2]) + "/" : "";
    const auto shot = [&](home::Home& h, int w, int t, const char* n) { if (!shots.empty()) ppm(h, w, t, shots + n + ".ppm"); };
    shelf::Shelf shelf(root + "/projetos");
    home::Home h(shelf, f);
    auto k = keeper(s, file);
    std::string went;
    bool pasted = false;
    h.density = 2.f;
    h.licence = k.get();
    h.pasteKey = [&] { pasted = true; };
    h.shop = [&](const std::string& u) { went = u; };
    h.layout(W, H);
    int64_t t = 1000;
    const auto tap = [&](home::Btn b, int i = -1) {
        const ui::Box z = h.boxOf(b, i);
        if (z.w <= 0) return false;
        h.tick(t += 300);
        h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t);
        h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t + 30);
        return true;
    };
    shot(h, W, H, "pro_inicio");
    OK(tap(home::Btn::Pro) && h.page() == home::Page::Pro);
    shot(h, W, H, "pro_vazio");
    OK(tap(home::Btn::Paste) && pasted);
    h.offerKey("nada", t);
    OK(tap(home::Btn::Activate) && h.typing());  // sem chave, abre o teclado
    OK(h.back());
    h.offerKey("chave " + KEY, t);
    h.tick(t += 6000);
    shot(h, W, H, "pro_chave");
    OK(tap(home::Btn::Activate));
    h.told(run(*k), t);
    OK(pro::on() && h.boxOf(home::Btn::Release).w > 0 && h.boxOf(home::Btn::Buy, 0).w <= 0);  // quem tem não vê preços
    shot(h, W, H, "pro_ativo");
    OK(tap(home::Btn::Release));
    h.told(run(*k), t);
    OK(!pro::on() && tap(home::Btn::Buy, 1) && went == STUDIO_PRO_LIFE && tap(home::Btn::Buy, 0) && went == STUDIO_PRO_MONTH);
    h.shop = nullptr;  // a versão para a Google Play
    OK(h.boxOf(home::Btn::Buy, 0).w <= 0 && h.boxOf(home::Btn::Activate).w > 0);
    h.tick(t += 9000);
    shot(h, W, H, "pro_play");
    OK(h.back() && h.page() == home::Page::Projects);
    std::printf(bad ? "%d falhas\n" : "OK\n", bad);
    return bad ? 1 : 0;
}
