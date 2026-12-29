// As passagens e as animações: começam e acabam no sítio, somadas dão a imagem inteira, cada uma é diferente das outras e tudo se grava.
#include <cstdio>
#include <set>

#include "studio_film.hpp"
#include "studio_scene.hpp"

using namespace studio;
static int bad = 0;
#define OK(c) do { if (!(c)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c); ++bad; } } while (0)

namespace {
constexpr int W = 64, H = 40;
std::vector<uint8_t> image(int k) {
    std::vector<uint8_t> v(W * H * 4, 255);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        uint8_t* q = &v[static_cast<size_t>(y * W + x) * 4];
        const bool in = std::abs(x - (k ? 20 : 42)) < 9 && std::abs(y - 20) < 9;
        q[0] = static_cast<uint8_t>(in ? 250 : k ? 200 : 30 + x); q[1] = static_cast<uint8_t>(in ? 240 : 90 + y); q[2] = static_cast<uint8_t>(in ? 20 : k ? 30 : 210);
    }
    return v;
}
double apart(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) { double s = 0; for (size_t i = 0; i < a.size(); ++i) s += std::abs(a[i] - b[i]); return s / static_cast<double>(a.size()); }
}  // namespace

int main() {
    const auto a = image(0), b = image(1);
    // passagens: do que sai ao que entra
    std::vector<std::vector<uint8_t>> seen;
    for (int j = 1; j < film::kJoints; ++j) {
        const double first = apart(film::crossed(j, 0.f, a, b, W, H), a), last = apart(film::crossed(j, 1.f, a, b, W, H), b);
        const bool noisy = j == film::Glitched || j == film::BadLine;  // estes nunca estão parados
        if (first > (noisy ? 45. : 2.5) || last > (noisy ? 45. : 2.5)) { std::printf("passagem %s: %.2f no princípio, %.2f no fim\n", film::kJointList[j].name, first, last); ++bad; }
        std::vector<uint8_t> all;
        for (const float u : {0.3f, 0.45f, 0.62f}) { const auto m = film::crossed(j, u, a, b, W, H); all.insert(all.end(), m.begin(), m.end()); }
        for (size_t k = 0; k < seen.size(); ++k) if (apart(seen[k], all) < 0.4) { std::printf("%s é igual a %s\n", film::kJointList[j].name, film::kJointList[k + 1].name); ++bad; }
        seen.push_back(std::move(all));
        // a mesma imagem dos dois lados, a destapar: nunca se vê o que está por trás
        if (film::kJointList[j].group == film::Showing && j != film::Burn) for (const float u : {0.2f, 0.5f, 0.8f}) if (const double d = apart(film::crossed(j, u, a, a, W, H), a); d > 1.) { std::printf("%s deixa ver o fundo: %.2f\n", film::kJointList[j].name, d); ++bad; }
    }
    std::set<std::string> names;
    for (const film::JointEntry& e : film::kJointList) OK(e.name && names.insert(e.name).second);

    // animações: acabam no sítio e a meio são todas diferentes
    seen.clear();
    for (int k = 1; k < film::kComes; ++k) {
        OK(apart(film::enlivened(0, k, 1.f, a, W, H), a) < 0.6 && apart(film::enlivened(1, k, 0.f, a, W, H), a) < 0.6);
        std::vector<uint8_t> all;
        for (const float u : {0.15f, 0.4f, 0.7f}) { const auto m = film::enlivened(0, k, u, a, W, H); all.insert(all.end(), m.begin(), m.end()); }
        for (size_t q = 0; q < seen.size(); ++q) if (apart(seen[q], all) < 0.4) { std::printf("%s é igual a %s\n", film::kComeNames[k], film::kComeNames[q + 1]); ++bad; }
        seen.push_back(std::move(all));
        OK(film::kComeNames[k] != nullptr);
    }
    for (int k = 1; k < film::kLoops; ++k) { double most = 0; for (int i = 0; i < 8; ++i) most = std::max(most, apart(film::enlivened(2, k, static_cast<float>(i) / 8.f, a, W, H), a)); if (most < 0.4) { std::printf("%s não mexe\n", film::kLoopNames[k]); ++bad; } }

    // no filme: entra, está, sai; num pedaço curto dividem o tempo; e grava-se
    film::Film f;
    film::Lane l;
    l.id = 1;
    film::Piece p;
    p.id = 7; p.kind = film::Text; p.name = "olá"; p.length = film::kRate * 4;
    p.lively.come = film::Fade; p.lively.go = film::FromLeft; p.lively.loop = film::Turning;
    l.pieces = {p};
    f.lanes = {l};
    OK(film::moves(f));
    const auto bytes = film::encode(f);
    film::Film g;
    OK(film::decode(bytes, &g) && g.lanes[0].pieces[0].lively == p.lively && film::encode(g) == bytes);
    film::Film old = f;
    old.lanes[0].pieces[0].lively = {};
    OK(!film::moves(old) && film::encode(old).size() < bytes.size());  // sem animações o ficheiro é o de sempre
    p.lively.come = 999; p.lively.goFor = -5; p.lively.pace = 400;
    const film::Lively t = film::tidy(p.lively);
    OK(t.come == 0 && t.goFor == film::kShortCome && t.pace == 100);
    // cortar ao meio: cada metade fica só com a ponta dela
    OK(film::split(f, 7, film::kRate * 2, 8) && f.lanes[0].pieces[0].lively.come == film::Fade && !f.lanes[0].pieces[0].lively.go && !f.lanes[0].pieces[1].lively.come && f.lanes[0].pieces[1].lively.go == film::FromLeft);
    std::printf(bad ? "studio_passages_test: %d erros\n" : "studio_passages_test OK\n", bad);
    return bad != 0;
}
