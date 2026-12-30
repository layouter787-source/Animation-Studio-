// Imagens na placa gráfica. Uma imagem envia-se uma só vez, com as suas reduções; andar, ampliar, rodar, esticar ou pôr em perspetiva é só
// mudar a matriz, e a amostra tira-se sempre do original. As bordas são geometria: ficam lisas pelo MSAA, como as de um traço.
#pragma once
#include <GLES3/gl3.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "studio_glstroke.hpp"
#include "studio_image.hpp"
#include "studio_png.hpp"

namespace studio::gl {

/** Uma imagem enviada. Apaga-se quando o último desenho que a mostra sai da memória. */
struct Picture {
    GLuint tex = 0;
    int w = 0, h = 0;
    Picture() = default;
    Picture(const Picture&) = delete;
    Picture& operator=(const Picture&) = delete;
    ~Picture() { if (tex) glDeleteTextures(1, &tex); }
    size_t bytes() const { return static_cast<size_t>(w) * h * 16 / 3; }
};

class Images {
public:
    bool init() {
        const std::string vs = std::string("#version 300 es\nprecision highp float;\n") + kBendVs +
            "uniform vec4 m; uniform vec2 o, size, wh; out vec2 uv;\n"
            "void main(){ uv = vec2(gl_VertexID & 1, gl_VertexID >> 1); vec2 p = uv * wh;\n"
            "  gl_Position = bentAt(vec2(m.x*p.x + m.z*p.y, m.y*p.x + m.w*p.y) + o, size); }";
        prog_ = link(vs.c_str(), "#version 300 es\nprecision highp float; uniform sampler2D image; in vec2 uv; out vec4 c; void main(){ c = texture(image, uv); }");
        if (!prog_) return false;
        bend_.find(prog_);
        m_ = glGetUniformLocation(prog_, "m"); o_ = glGetUniformLocation(prog_, "o");
        size_ = glGetUniformLocation(prog_, "size"); wh_ = glGetUniformLocation(prog_, "wh");
        glUseProgram(prog_);
        glUniform1i(glGetUniformLocation(prog_, "image"), 0);
        const char* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        sharp_ = ext && std::strstr(ext, "GL_EXT_texture_filter_anisotropic");
        return true;
    }
    void release() { if (prog_) glDeleteProgram(prog_); prog_ = 0; known_.clear(); }

    /** A imagem [blob] do projeto, se já cá está (noutro frame, ou noutro pedaço da mesma). */
    std::shared_ptr<const Picture> find(int64_t blob) {
        const auto it = known_.find(blob);
        return blob < 0 || it == known_.end() ? nullptr : it->second.lock();
    }
    std::shared_ptr<const Picture> add(int64_t blob, const png::Image& img) {
        auto p = std::make_shared<Picture>();
        p->w = img.w; p->h = img.h;
        bool clear = false;
        for (size_t i = 3; i < img.rgba.size() && !clear; i += 4) clear = img.rgba[i] != 255;
        std::vector<uint8_t> px(clear ? img.rgba.size() : 0);  // premultiplicada: nem as reduções nem a borda puxam a cor do que é transparente
        for (size_t i = 0; i + 3 < px.size(); i += 4) {
            const int a = img.rgba[i + 3];
            for (int k = 0; k < 3; ++k) px[i + k] = a == 255 ? img.rgba[i + k] : static_cast<uint8_t>((img.rgba[i + k] * a + 127) / 255);
            px[i + 3] = static_cast<uint8_t>(a);
        }
        int levels = 1;
        while ((std::max(img.w, img.h) >> levels) > 0) ++levels;
        glGenTextures(1, &p->tex);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, p->tex);
        glTexStorage2D(GL_TEXTURE_2D, levels, GL_RGBA8, img.w, img.h);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, img.w, img.h, GL_RGBA, GL_UNSIGNED_BYTE, clear ? px.data() : img.rgba.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (sharp_) glTexParameterf(GL_TEXTURE_2D, 0x84FE, 4.f);  // esticada ou em perspetiva não fica mole
        for (auto it = known_.begin(); it != known_.end();) it = it->second.expired() ? known_.erase(it) : std::next(it);
        if (blob >= 0) known_[blob] = p;
        return p;
    }
    /** Mudou um bocado da imagem ([x0], [y0]) a ([x1], [y1]): envia-se só esse, em todas as reduções. */
    static void patch(const Picture& p, const png::Image& img, int x0, int y0, int x1, int y1) {
        if (img.w != p.w || img.h != p.h) return;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, p.tex);
        x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(img.w, x1); y1 = std::min(img.h, y1);
        std::vector<uint8_t> was, px;
        int wx = 0, wy = 0, ww = 0, wh = 0;  // o bocado que se enviou no tamanho anterior
        for (int k = 0; x1 > x0 && y1 > y0; ++k) {
            const int W = std::max(1, img.w >> k), H = std::max(1, img.h >> k);
            if (k) {  // o de metade, com os pontos inteiros por cima do que mudou
                x0 = std::max(0, x0 / 2); y0 = std::max(0, y0 / 2); x1 = std::min(W, (x1 + 1) / 2); y1 = std::min(H, (y1 + 1) / 2);
                if (x1 <= x0) { x0 = std::min(x0, W - 1); x1 = x0 + 1; }
                if (y1 <= y0) { y0 = std::min(y0, H - 1); y1 = y0 + 1; }
            }
            const int w = x1 - x0, h = y1 - y0;
            px.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
                uint8_t* o = &px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
                if (!k) {
                    const uint8_t* q = &img.rgba[(static_cast<size_t>(y0 + y) * static_cast<size_t>(img.w) + static_cast<size_t>(x0 + x)) * 4];
                    for (int c = 0; c < 3; ++c) o[c] = static_cast<uint8_t>((q[c] * q[3] + 127) / 255);
                    o[3] = q[3];
                    continue;
                }
                int s[4] = {2, 2, 2, 2};
                for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
                    const int u = std::max(0, std::min(ww - 1, (x0 + x) * 2 + i - wx)), v = std::max(0, std::min(wh - 1, (y0 + y) * 2 + j - wy));
                    const uint8_t* q = &was[(static_cast<size_t>(v) * static_cast<size_t>(ww) + static_cast<size_t>(u)) * 4];
                    for (int c = 0; c < 4; ++c) s[c] += q[c];
                }
                for (int c = 0; c < 4; ++c) o[c] = static_cast<uint8_t>(s[c] / 4);
            }
            glTexSubImage2D(GL_TEXTURE_2D, k, x0, y0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            if (W == 1 && H == 1) break;
            was.swap(px); wx = x0; wy = y0; ww = w; wh = h;
        }
    }
    /** O que cá está de [blob] já não é o que está guardado: volta a enviar-se quando fizer falta. */
    void forget(int64_t blob) { known_.erase(blob); }
    /** [m]: a imagem na folha; [X]: a vista com o lugar. O alvo tem [w] x [h]. */
    void draw(const Picture& p, const image::Affine& m, const Xform& X, int w, int h, GLuint emptyVao) {
        Xform flat = X.straight();
        float k[4], ox, oy;
        flat.linear(k);
        flat.apply(m.tx, m.ty, &ox, &oy);
        glUseProgram(prog_);
        bend_.set(X);
        glUniform4f(m_, k[0] * m.a + k[2] * m.b, k[1] * m.a + k[3] * m.b, k[0] * m.c + k[2] * m.d, k[1] * m.c + k[3] * m.d);
        glUniform2f(o_, ox, oy);
        glUniform2f(size_, static_cast<float>(w), static_cast<float>(h));
        glUniform2f(wh_, static_cast<float>(p.w), static_cast<float>(p.h));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, p.tex);
        blendFor(canvas::Layer::OVER);
        glDisable(GL_CULL_FACE);
        glBindVertexArray(emptyVao);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
    }

private:
    GLuint prog_ = 0;
    BendAt bend_;
    GLint m_ = -1, o_ = -1, size_ = -1, wh_ = -1;
    bool sharp_ = false;
    std::map<int64_t, std::weak_ptr<const Picture>> known_;
};

}  // namespace studio::gl
