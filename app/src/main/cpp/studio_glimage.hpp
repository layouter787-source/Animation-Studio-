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
