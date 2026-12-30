// Os selos: SHA-256 e SHA-512 de textos conhecidos, as assinaturas do RFC 8032 e 60 feitas por outra biblioteca, e as que não podem passar:
// um bit mudado na mensagem, na assinatura ou na chave, S maior do que L, chave que não está na curva, base64 com letras a mais.
#include <cstdio>
#include <string>
#include <vector>
#include "seal_cases.hpp"
#include "studio_seal.hpp"
using namespace studio;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)

static std::vector<uint8_t> unhex(const char* s) {
    std::vector<uint8_t> v;
    for (size_t i = 0; s[i] && s[i + 1]; i += 2) v.push_back(static_cast<uint8_t>(std::stoi(std::string(s + i, 2), nullptr, 16)));
    return v;
}

int main() {
    for (const auto& h : cases::kHash) {
        const std::vector<uint8_t> m = unhex(h.msg);
        const auto a = seal::sha256(m.data(), m.size());
        const auto b = seal::sha512(m.data(), m.size());
        OK(seal::hex(a.data(), a.size()) == h.h256);
        OK(seal::hex(b.data(), b.size()) == h.h512);
    }
    OK(seal::sha256hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    int n = 0;
    for (const auto& c : cases::kGood) {
        std::vector<uint8_t> key = unhex(c.key), msg = unhex(c.msg), sig = unhex(c.sig);
        OK(key.size() == 32 && sig.size() == 64);
        OK(seal::verify(key.data(), msg.data(), msg.size(), sig.data()));
        if (n++ % 6) continue;  // os casos maus, num de cada seis
        for (const int bit : {0, 7, 100, 255, 256, 300, 511}) {
            std::vector<uint8_t> s = sig;
            s[bit / 8] ^= static_cast<uint8_t>(1u << (bit % 8));
            OK(!seal::verify(key.data(), msg.data(), msg.size(), s.data()));
        }
        if (!msg.empty()) { std::vector<uint8_t> m = msg; m[m.size() / 2] ^= 1; OK(!seal::verify(key.data(), m.data(), m.size(), sig.data())); }
        { std::vector<uint8_t> m = msg; m.push_back(0); OK(!seal::verify(key.data(), m.data(), m.size(), sig.data())); }
        { std::vector<uint8_t> k = key; k[5] ^= 0x10; OK(!seal::verify(k.data(), msg.data(), msg.size(), sig.data())); }
        {   // S + L: o mesmo ponto, outra escrita; não pode passar
            std::vector<uint8_t> s = sig;
            int carry = 0;
            for (int i = 0; i < 32; ++i) { const int v = s[32 + i] + seal::ed::kL[i] + carry; s[32 + i] = static_cast<uint8_t>(v); carry = v >> 8; }
            if (!carry) OK(!seal::verify(key.data(), msg.data(), msg.size(), s.data()));
        }
    }
    OK(n > 60);

    // uma chave que não é ponto da curva, e uma com y maior do que p
    std::vector<uint8_t> key = unhex(cases::kGood[1].key), msg = unhex(cases::kGood[1].msg), sig = unhex(cases::kGood[1].sig);
    std::vector<uint8_t> bad(32, 0xFF);
    bad[31] = 0x7F;
    OK(!seal::verify(bad.data(), msg.data(), msg.size(), sig.data()));
    bad.assign(32, 0);
    bad[0] = 2;  // y = 2 não está na curva
    seal::ed::Point p;
    OK(!seal::ed::decode(bad.data(), &p));
    // o ponto de partida volta a escrever-se igual
    uint8_t b[32];
    seal::ed::encode(seal::ed::consts().base, b);
    OK(b[0] == 0x58 && b[31] == 0x66 && seal::ed::consts().ok);
    // L vezes o ponto de partida dá o zero
    uint8_t z[32];
    seal::ed::encode(seal::ed::times(seal::ed::consts().base, seal::ed::kL), z);
    OK(z[0] == 1 && z[31] == 0);

    // base64
    std::vector<uint8_t> out;
    OK(seal::unbase64("TUIOxyIgRe4Mz4vqkdzQJRhzNzeoS0BLhxAmH0fzaag=", &out) && out.size() == 32 && out[0] == 0x4d && out[31] == 0xa8);
    OK(seal::unbase64("_-8", &out) && out.size() == 2 && out[0] == 0xff && out[1] == 0xef);
    OK(!seal::unbase64("ab!c", &out) && !seal::unbase64("a", &out) && !seal::unbase64("_-9", &out) && !seal::unbase64("AB===", &out));
    for (int len = 0; len < 40; ++len) {
        std::vector<uint8_t> v(len);
        for (int i = 0; i < len; ++i) v[i] = static_cast<uint8_t>(i * 37 + len);
        OK(seal::unbase64(seal::base64url(v.data(), v.size()), &out) && out == v);
    }
    std::printf("selos: tudo certo (%d assinaturas)\n", n);
    return 0;
}
