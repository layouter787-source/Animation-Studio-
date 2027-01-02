#pragma once
// Onde a app pinta dentro da janela. Com a câmara do telemóvel num recorte do ecrã, a janela vai até à beira (sem a faixa preta que o Android
// punha) e a app fica no retângulo seguro ao lado dele: tudo o que se pinta na janela anda [x], [y] píxeis. Nas páginas à parte nada muda.
// Quem pinta usa port e cut em vez de glViewport e glScissor.
#include <GLES3/gl3.h>

namespace studio::gl {

struct Origin { int x = 0, y = 0; };
/** Onde começa a app na janela, em píxeis da janela (y de baixo para cima, como o GL). */
inline Origin& origin() { static Origin o; return o; }
inline bool onWindow() {
    if (origin().x == 0 && origin().y == 0) return false;
    GLint f = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &f);
    return f == 0;
}
inline void port(GLint x, GLint y, GLsizei w, GLsizei h) {
    if (onWindow()) { x += origin().x; y += origin().y; }
    glViewport(x, y, w, h);
}
inline void cut(GLint x, GLint y, GLsizei w, GLsizei h) {
    if (onWindow()) { x += origin().x; y += origin().y; }
    glScissor(x, y, w, h);
}

}  // namespace studio::gl
