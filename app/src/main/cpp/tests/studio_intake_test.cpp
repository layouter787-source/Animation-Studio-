#include "studio_intake.hpp"

#include <cstdio>
#include <cstring>

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; std::printf("FALHA linha %d: %s\n", __LINE__, #c); } } while (0)

static std::vector<int64_t> steady(int n, double fps, int64_t from = 0) {
    std::vector<int64_t> t;
    for (int i = 0; i < n; ++i) t.push_back(from + static_cast<int64_t>(i * 1e6 / fps));
    return t;
}
static bool each(const std::vector<int>& f, int n) {
    if (static_cast<int>(f.size()) != n) return false;
    for (int i = 0; i < n; ++i) if (f[static_cast<size_t>(i)] != i) return false;
    return true;
}

int main() {
    const auto is = [](int w, int h, const char* n) { return std::strcmp(intake::formatName(w, h), n) == 0; };
    CHECK(is(1080, 1920, "TikTok, Reels e Shorts") && is(720, 1280, "TikTok, Reels e Shorts") && is(1920, 1080, "YouTube"));
    CHECK(is(1080, 1080, "Quadrado") && is(1080, 1350, "Publicação do Instagram") && is(1000, 300, "Livre") && is(0, 0, "Livre"));
    CHECK(intake::sheetFor(1080, 1920) == std::make_pair(1080, 1920));
    CHECK(intake::sheetFor(1081, 607).first % 2 == 0 && intake::sheetFor(1081, 607).second % 2 == 0);
    CHECK(intake::sheetFor(8000, 4000) == std::make_pair(3840, 1920));

    // imagem a imagem à velocidade do vídeo, mesmo nas "quebradas" e nos compridos, comece ele no instante que começar
    for (const double fps : {12.0, 23.976, 24.0, 25.0, 29.97, 30.0, 50.0, 59.94}) {
        const std::vector<int64_t> t = steady(9000, fps, 40000);
        const int p = intake::fpsFor(t);
        CHECK(p == static_cast<int>(std::lround(fps)));
        CHECK(each(intake::framesOf(t, p), 9000));
    }
    // noutra velocidade dura o mesmo: 4 segundos são 48 frames a 12, saltando imagens por igual
    const std::vector<int> slow = intake::framesOf(steady(120, 30), 12);
    CHECK(slow.size() == 48 && slow.front() <= 1 && slow.back() >= 117);
    for (size_t i = 1; i < slow.size(); ++i) CHECK(slow[i] - slow[i - 1] == 2 || slow[i] - slow[i - 1] == 3);
    const std::vector<int> fast = intake::framesOf(steady(24, 24), 48);
    CHECK(fast.size() == 48 && fast[0] == 0 && fast[1] == 0 && fast[2] == 1 && fast[47] == 23);
    // ritmo irregular: uma imagem que ficou parada 3 vezes o tempo ocupa 3 frames
    std::vector<int64_t> odd = steady(30, 30);
    odd.erase(odd.begin() + 11, odd.begin() + 13);
    const std::vector<int> v = intake::framesOf(odd, intake::fpsFor(odd));
    CHECK(v.size() == 30 && v[10] == 10 && v[11] == 10 && v[12] == 10 && v[13] == 11 && v[29] == 27);
    CHECK(intake::framesOf({}, 24).empty() && each(intake::framesOf({0}, 24), 1) && intake::fpsFor({0}) == 24);

    const intake::Spot in = intake::spotFor(1080, 1920, 1920, 1080), over = intake::spotFor(1080, 1920, 1920, 1080, true);
    CHECK(std::fabs(in.scale - 0.5625f) < 1e-4f && std::fabs(in.y) < 1e-3f && std::fabs(in.x - 656.25f) < 0.01f);
    CHECK(over.x == 0.f && over.y < 0.f && std::fabs(over.scale - 1920.f / 1080.f) < 1e-4f);

    // por número e não por ordem do alfabeto; o que falta segura o anterior; o resto fica à parte
    const auto s = intake::sequences({"cena_10.png", "cena_9.PNG", "gato.png", "cena_12.png", "cena_8.png"});
    CHECK(s.size() == 2 && s[0].name == "cena" && s[0].missing == 1 && s[0].files == std::vector<int>({4, 1, 0, 3}));
    CHECK(s[0].frames == std::vector<int>({4, 1, 0, 0, 3}) && s[1].name == "gato" && s[1].frames == std::vector<int>({2}));
    // fotografias da câmara: os números saltam muito e não são frames em falta
    const auto photos = intake::sequences({"IMG_20260101.jpg", "IMG_20260301.jpg"});
    CHECK(photos.size() == 1 && photos[0].missing == 0 && photos[0].frames.size() == 2);
    CHECK(intake::sequences({}).empty() && intake::sequences({"7.png", "8.png"})[0].frames.size() == 2);

    if (!fails) std::puts("studio_intake_test OK");
    return fails != 0;
}
