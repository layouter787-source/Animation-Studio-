// Memória da GPU a que se vai juntando sempre no fim: um traço novo num desenho cheio só envia o traço novo, e o que já lá está não fica também guardado
// no processador. O que está escrito nunca muda, por isso a GPU pode estar a pintar com ele enquanto se junta mais.
#pragma once
#include <GLES3/gl3.h>

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace studio::gl {

struct Growing {
    GLuint id = 0;
    size_t used = 0, room = 0;  // em bytes

    void add(const void* data, size_t bytes) {
        if (!bytes) return;
        if (!used) {  // do princípio: fica com o tamanho certo, sem esperar por quem ainda esteja a pintar com o que lá estava
            if (!id) glGenBuffers(1, &id);
            glBindBuffer(GL_COPY_WRITE_BUFFER, id);
            glBufferData(GL_COPY_WRITE_BUFFER, static_cast<GLsizeiptr>(bytes), data, GL_STATIC_DRAW);
            used = room = bytes;
            return;
        }
        if (used + bytes > room) grow(std::max(used + bytes, used + used / 2));
        glBindBuffer(GL_COPY_WRITE_BUFFER, id);
        void* const at = glMapBufferRange(GL_COPY_WRITE_BUFFER, static_cast<GLintptr>(used), static_cast<GLsizeiptr>(bytes), GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT);
        if (at) std::memcpy(at, data, bytes);
        if (!at || glUnmapBuffer(GL_COPY_WRITE_BUFFER) != GL_TRUE) glBufferSubData(GL_COPY_WRITE_BUFFER, static_cast<GLintptr>(used), static_cast<GLsizeiptr>(bytes), data);
        used += bytes;
    }
    /** O mesmo que está em [o]. */
    void copy(const Growing& o) {
        release();
        if (!o.used) return;
        glGenBuffers(1, &id);
        glBindBuffer(GL_COPY_WRITE_BUFFER, id);
        glBufferData(GL_COPY_WRITE_BUFFER, static_cast<GLsizeiptr>(o.used), nullptr, GL_STATIC_DRAW);
        from(o.id, o.used);
        used = room = o.used;
    }
    /** O que se juntar a seguir começa do princípio. */
    void restart() { used = 0; }
    void release() {
        if (id) glDeleteBuffers(1, &id);
        id = 0; used = room = 0;
    }

private:
    static void from(GLuint other, size_t bytes) {
        glBindBuffer(GL_COPY_READ_BUFFER, other);
        glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, 0, 0, static_cast<GLsizeiptr>(bytes));
        glBindBuffer(GL_COPY_READ_BUFFER, 0);
    }
    void grow(size_t to) {
        GLuint more = 0;
        glGenBuffers(1, &more);
        glBindBuffer(GL_COPY_WRITE_BUFFER, more);
        glBufferData(GL_COPY_WRITE_BUFFER, static_cast<GLsizeiptr>(to), nullptr, GL_STATIC_DRAW);
        from(id, used);
        glDeleteBuffers(1, &id);
        id = more; room = to;
    }
};

}  // namespace studio::gl
