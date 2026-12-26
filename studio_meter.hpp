// Medidor do zoom (provisório, sai na versão final): junta os tempos das imagens desenhadas enquanto há dois dedos na folha e,
// ao levantar, resume-os numa linha que se vê no ecrã. Sem Android nem GL.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

namespace studio::meter {

class Zoom {
public:
    static constexpr int kMinFrames = 10;  // menos do que isto não chega para dizer nada

    bool active() const { return frames_ > 0 || samples_ > 0; }

    /** [samples]: posições dos dedos recebidas num evento (com as intermédias). */
    void touch(int samples, int64_t tMs) {
        if (samples_ == 0) firstTouch_ = tMs;
        samples_ += samples;
        lastTouch_ = tMs;
    }

    /**
     * Uma imagem: começou em [startMs] e ficou entregue em [endMs]; [cpuMs] a prepará-la no processador; [gpuMs] à espera que a
     * GPU acabasse (negativo nas imagens em que não se mediu).
     */
    void frame(double startMs, double endMs, double cpuMs, double gpuMs) {
        const double gap = endMs - lastEnd_;
        if (frames_ > 0 && gap < 250.0) { intervalSum_ += gap; ++intervals_; }  // dedos parados não contam como lentidão
        lastEnd_ = endMs;
        ++frames_;
        worst_ = std::max(worst_, endMs - startMs);
        cpuSum_ += cpuMs;
        if (gpuMs >= 0) { gpuSum_ += gpuMs; ++gpuCount_; }
    }

    /** A linha a mostrar ([what]: modo e conteúdo), ou vazio se houve poucas imagens. Recomeça do zero. */
    std::string finish(const std::string& what) {
        std::string line;
        if (frames_ >= kMinFrames && intervals_ > 0) {
            const double fps = 1000.0 * intervals_ / std::max(1.0, intervalSum_);
            const int64_t span = lastTouch_ - firstTouch_;
            const int rate = span > 0 ? static_cast<int>(1000.0 * samples_ / static_cast<double>(span) + 0.5) : 0;
            char text[200];
            std::snprintf(text, sizeof text, "Zoom %.0f fps · pior %.0f ms · CPU %.0f · GPU %.0f ms · %d toques/s · %s",
                          fps, worst_, cpuSum_ / frames_, gpuCount_ ? gpuSum_ / gpuCount_ : 0.0, rate, what.c_str());
            line = text;
        }
        *this = Zoom{};
        return line;
    }

private:
    int frames_ = 0, intervals_ = 0, gpuCount_ = 0, samples_ = 0;
    double lastEnd_ = 0, intervalSum_ = 0, worst_ = 0, cpuSum_ = 0, gpuSum_ = 0;
    int64_t firstTouch_ = 0, lastTouch_ = 0;
};

}  // namespace studio::meter
