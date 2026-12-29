// Gravar a voz por cima da animação: o microfone, o que ele ouviu, e o ficheiro que daí sai (WAV, 16 bits, um canal).
//
// O microfone demora um bocado a ligar-se, e diz a que horas ouviu cada amostra. A animação só começa quando já se está a ouvir; no fim
// deita-se fora o que se gravou antes disso ([Recorder::take]), e a voz fica certa com a imagem que se estava a ver.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "studio_sound.hpp"

namespace studio::sound {

/** Por onde entra o som. */
struct Microphone {
    virtual ~Microphone() = default;
    /** Começa a dar a [in], noutro fio, amostras de um canal a [kRate]; [when]: a que horas (ms) se ouviu a primeira delas. Não demora. */
    virtual void start(std::function<void(const float*, int, double when)> in) = 0;
    /** Só volta quando já não dá mais nenhuma. */
    virtual void stop() = 0;
    /** Não se conseguiu ligar, ou deixou de funcionar. */
    virtual bool lost() { return false; }
};

class Recorder {
public:
    static constexpr int64_t kMost = int64_t{kRate} * 60 * 10;
    static constexpr int kPeak = kRate / 25;  // amostras por risco da onda
    ~Recorder() { drop(); }

    void microphone(std::unique_ptr<Microphone> m) { drop(); mic_ = std::move(m); }
    bool able() const { return mic_ != nullptr; }
    bool on() const { return on_; }
    void start() {
        if (!mic_) return;
        drop();
        on_ = true;
        mic_->start([this](const float* s, int n, double when) {
            std::lock_guard<std::mutex> g(m_);
            if (static_cast<int64_t>(heard_.size()) >= kMost) return;
            // a hora do princípio afina-se no primeiro segundo: as primeiras contas do telemóvel vêm tremidas
            if (heard_.size() < static_cast<size_t>(kRate)) began_ = when - static_cast<double>(heard_.size()) * 1000. / kRate;
            for (int i = 0; i < n; ++i) {
                const float v = std::isfinite(s[i]) ? std::max(-1.f, std::min(1.f, s[i])) : 0.f;
                if (heard_.size() % kPeak == 0) peaks_.push_back(0.f);
                peaks_.back() = std::max(peaks_.back(), std::fabs(v));
                heard_.push_back(static_cast<int16_t>(std::lround(v * 32767.f)));
            }
        });
    }
    /** Quantas amostras já se ouviram. */
    int64_t count() const { std::lock_guard<std::mutex> g(m_); return static_cast<int64_t>(heard_.size()); }
    bool full() const { return count() >= kMost; }
    bool lost() const { return on_ && mic_->lost(); }
    /** Os últimos [n] riscos da onda, de 0 a 1, do mais antigo para o mais novo. */
    std::vector<float> wave(size_t n) const {
        std::lock_guard<std::mutex> g(m_);
        return {peaks_.end() - static_cast<std::ptrdiff_t>(std::min(n, peaks_.size())), peaks_.end()};
    }
    /** Pára e dá o que se ouviu desde as [from] (ms). */
    std::vector<int16_t> take(int64_t from) {
        hush();
        const int64_t skip = std::max<int64_t>(0, std::min<int64_t>(static_cast<int64_t>(heard_.size()), std::llround((static_cast<double>(from) - began_) * kRate / 1000.)));
        std::vector<int16_t> out(heard_.begin() + static_cast<std::ptrdiff_t>(skip), heard_.end());
        drop();
        return out;
    }
    /** Pára e esquece. */
    void drop() { hush(); heard_ = {}; peaks_.clear(); began_ = 0.; }

private:
    void hush() { if (on_) mic_->stop(); on_ = false; }

    std::unique_ptr<Microphone> mic_;
    mutable std::mutex m_;
    std::vector<int16_t> heard_;
    std::vector<float> peaks_;
    double began_ = 0.;
    bool on_ = false;
};

/** Uma voz gravada baixinho sobe até se ouvir bem (no máximo 4 vezes); uma alta fica como está. */
inline void lift(std::vector<int16_t>& s) {
    int most = 0;
    for (const int16_t v : s) most = std::max(most, std::abs(static_cast<int>(v)));
    const float k = std::min(4.f, 26000.f / static_cast<float>(std::max(1, most)));
    if (k > 1.f) for (int16_t& v : s) v = static_cast<int16_t>(std::lround(static_cast<float>(v) * k));
}

inline std::vector<uint8_t> wav(const std::vector<int16_t>& s) {
    std::vector<uint8_t> f;
    f.reserve(44 + s.size() * 2);
    const auto text = [&](const char* t) { f.insert(f.end(), t, t + 4); };
    const auto num = [&](uint32_t v, int n) { for (int i = 0; i < n; ++i) f.push_back(static_cast<uint8_t>(v >> (8 * i))); };
    const uint32_t size = static_cast<uint32_t>(s.size() * 2);
    text("RIFF"); num(36 + size, 4); text("WAVE");
    text("fmt "); num(16, 4); num(1, 2); num(1, 2); num(static_cast<uint32_t>(kRate), 4); num(static_cast<uint32_t>(kRate) * 2, 4); num(2, 2); num(16, 2);
    text("data"); num(size, 4);
    for (const int16_t v : s) num(static_cast<uint16_t>(v), 2);
    return f;
}

}  // namespace studio::sound
