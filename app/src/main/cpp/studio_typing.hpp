// Um campo de texto. Escreve-se com o teclado do telemóvel: quem fala com ele (studio_keyboard.hpp) entrega aqui o texto e o cursor;
// este ficheiro só guarda e desenha.
#pragma once
#include <algorithm>
#include <string>

#include "studio_painter.hpp"

namespace studio::typing {

struct Field {
    std::string text;    // UTF-8
    size_t caret = 0;    // em bytes
    bool all = false;    // está tudo escolhido: o que se escrever substitui
    bool digits = false;
    int limit = 24;      // letras
    int serial = 0;      // sobe quando o texto muda do nosso lado, ou se volta a pedir o teclado

    void set(const std::string& t) { text = t; caret = t.size(); all = !t.empty(); ++serial; }
    void clear() { set({}); }
    /** O que veio do teclado. */
    void receive(const std::string& t, size_t at, bool whole) {
        text.clear();
        for (const char c : t) if (digits ? c >= '0' && c <= '9' : static_cast<unsigned char>(c) >= ' ') text += c;
        caret = std::min(at, text.size());
        all = whole && !text.empty();
    }
    /** O texto sem espaços nas pontas. */
    std::string value() const {
        const size_t a = text.find_first_not_of(' '), b = text.find_last_not_of(' ');
        return a == std::string::npos ? std::string() : text.substr(a, b - a + 1);
    }
    static ui::Box clearBox(const ui::Box& b, float density) { return ui::Box{b.x + b.w - 34.f * density, b.y, 34.f * density, b.h}; }
    /** O texto a partir de [x], com o cursor. */
    void drawText(ui::Painter& g, const font::Font& f, const ui::Box& b, float x, float size, float density, const char* hint, bool active) const {
        const float base = b.y + b.h * 0.5f + size * 0.36f;
        if (active && all) g.rrect(ui::Box{x - 3.f * density, b.y + 6.f * density, f.width(text, size) + 6.f * density, b.h - 12.f * density}, 4.f * density, (ui::theme::kBlue & 0xFFFFFFu) | 0x80000000u);
        if (text.empty() && hint) g.text(f, hint, x, base, size, ui::theme::kSoft);
        g.text(f, text, x, base, size, ui::theme::kStrong);
        if (active && !all) g.rrect(ui::Box{x + f.width(text.substr(0, caret), size) + density, b.y + 7.f * density, 1.5f * density, b.h - 14.f * density}, 0.f, ui::theme::kAccent);
    }
    void draw(ui::Painter& g, const font::Font& f, const ui::Box& b, float density, const char* hint) const {
        g.rrect(b, 9.f * density, ui::theme::kDark);
        g.border(b, ui::theme::kKey * density, density, ui::theme::kAccent);
        const float size = 14.f * density, room = b.w - 50.f * density;  // num texto comprido vê-se a parte onde está o cursor
        g.clip(ui::Box{b.x + 6.f * density, b.y, b.w - (text.empty() ? 12.f : 40.f) * density, b.h});
        drawText(g, f, b, b.x + 12.f * density - std::max(0.f, f.width(text.substr(0, caret), size) - room), size, density, hint, true);
        g.unclip();
        if (!text.empty()) g.icon(ui::path::kClose, clearBox(b, density), 16.f * density, ui::theme::kInk);
    }
};

/** Quanto do ecrã o teclado tapa: o que o sistema diz ou, enquanto não diz, um pouco mais de metade. */
inline float covered(float told, float screenH) { return told > 0 ? std::min(told, screenH * 0.75f) : screenH * 0.55f; }

}  // namespace studio::typing
