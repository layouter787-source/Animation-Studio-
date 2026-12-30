// O microfone do telemóvel (AAudio, do próprio Android). Lê-se num fio nosso, que pode esperar e guardar à vontade.
#pragma once
#include <aaudio/AAudio.h>

#include <atomic>
#include <cstdint>
#include <ctime>
#include <functional>
#include <thread>
#include <utility>

#include "studio_voice.hpp"

namespace studio::sound {

class PhoneMic : public Microphone {
public:
    ~PhoneMic() override { stop(); }
    void start(std::function<void(const float*, int, double)> in) override {
        stop();
        quit_ = lost_ = false;
        thread_ = std::thread([this, in = std::move(in)] { if (!listen(in)) lost_ = true; });
    }
    void stop() override { quit_ = true; if (thread_.joinable()) thread_.join(); }
    bool lost() override { return lost_; }

private:
    static AAudioStream* open() {
        AAudioStreamBuilder* b = nullptr;
        if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return nullptr;
        AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT);
        AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(b, 1);
        AAudioStreamBuilder_setSampleRate(b, static_cast<int32_t>(kRate));
        AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
        AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_NONE);
        AAudioStreamBuilder_setInputPreset(b, AAUDIO_INPUT_PRESET_VOICE_RECOGNITION);
        AAudioStream* s = nullptr;
        const bool ok = AAudioStreamBuilder_openStream(b, &s) == AAUDIO_OK;
        AAudioStreamBuilder_delete(b);
        if (!ok) return nullptr;
        if (AAudioStream_getFormat(s) == AAUDIO_FORMAT_PCM_FLOAT && AAudioStream_getChannelCount(s) == 1 && AAudioStream_getSampleRate(s) == kRate && AAudioStream_requestStart(s) == AAUDIO_OK) return s;
        AAudioStream_close(s);
        return nullptr;
    }
    /** false = falhou. */
    bool listen(const std::function<void(const float*, int, double)>& in) {
        AAudioStream* const s = open();
        if (!s) return false;
        float part[kRate / 50];
        int64_t total = 0;
        bool fine = true;
        while (!quit_) {
            const aaudio_result_t n = AAudioStream_read(s, part, kRate / 50, int64_t{100} * 1000000);
            if (n < 0) { fine = false; break; }
            if (n == 0) continue;
            int64_t frame = 0, at = 0;
            double when;
            if (AAudioStream_getTimestamp(s, CLOCK_MONOTONIC, &frame, &at) == AAUDIO_OK) when = static_cast<double>(at) / 1e6 + static_cast<double>(total - frame) * 1000. / kRate;
            else { timespec t{}; clock_gettime(CLOCK_MONOTONIC, &t); when = static_cast<double>(t.tv_sec) * 1000. + static_cast<double>(t.tv_nsec) / 1e6 - static_cast<double>(n) * 1000. / kRate; }
            in(part, n, when);
            total += n;
        }
        AAudioStream_requestStop(s);
        AAudioStream_close(s);
        return fine;
    }

    std::thread thread_;
    std::atomic<bool> quit_{false}, lost_{false};
};

}  // namespace studio::sound
