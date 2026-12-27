// O altifalante do telemóvel (AAudio, do próprio Android). Diz o que já se ouviu de facto, com o atraso dos auscultadores sem fios incluído:
// é esse o relógio da reprodução.
#pragma once
#include <aaudio/AAudio.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <ctime>
#include <functional>
#include <mutex>
#include <utility>

#include "studio_sound.hpp"

namespace studio::sound {

class Phone : public Speaker {
public:
    ~Phone() override { stop(); }
    bool start(std::function<void(float*, int)> fill) override {
        stop();
        fill_ = std::move(fill);
        lost_ = false;
        AAudioStreamBuilder* b = nullptr;
        if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
        AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(b, 2);
        AAudioStreamBuilder_setSampleRate(b, static_cast<int32_t>(kRate));
        AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
        AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_NONE);  // folga em vez de pressa: não falha com o telemóvel ocupado
        AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_MEDIA);
        AAudioStreamBuilder_setContentType(b, AAUDIO_CONTENT_TYPE_MOVIE);
        AAudioStreamBuilder_setDataCallback(b, &Phone::more, this);
        AAudioStreamBuilder_setErrorCallback(b, &Phone::error, this);
        AAudioStream* s = nullptr;
        const bool ok = AAudioStreamBuilder_openStream(b, &s) == AAUDIO_OK;
        AAudioStreamBuilder_delete(b);
        if (!ok) return false;
        if (AAudioStream_getFormat(s) != AAUDIO_FORMAT_PCM_FLOAT || AAudioStream_getChannelCount(s) != 2 || AAudioStream_getSampleRate(s) != kRate || AAudioStream_requestStart(s) != AAUDIO_OK) {
            AAudioStream_close(s);
            return false;
        }
        std::lock_guard<std::mutex> g(m_);
        stream_ = s;
        return true;
    }
    void stop() override {
        AAudioStream* s = nullptr;
        { std::lock_guard<std::mutex> g(m_); s = std::exchange(stream_, nullptr); }
        if (!s) return;
        AAudioStream_requestStop(s);
        aaudio_stream_state_t now = AAUDIO_STREAM_STATE_UNINITIALIZED;
        AAudioStream_waitForStateChange(s, AAUDIO_STREAM_STATE_STOPPING, &now, int64_t{200} * 1000000);
        AAudioStream_close(s);  // só volta depois de o fio do som ter saído
    }
    int64_t heard() override {
        std::lock_guard<std::mutex> g(m_);
        if (!stream_) return 0;
        int64_t frame = 0, when = 0;
        if (AAudioStream_getTimestamp(stream_, CLOCK_MONOTONIC, &frame, &when) != AAUDIO_OK) return 0;  // ainda nada saiu
        timespec t{};
        clock_gettime(CLOCK_MONOTONIC, &t);
        const int64_t since = int64_t{t.tv_sec} * 1000000000 + t.tv_nsec - when;
        return std::max<int64_t>(0, std::min(frame + since * kRate / 1000000000, AAudioStream_getFramesWritten(stream_)));
    }
    bool lost() override { return lost_; }

private:
    static aaudio_data_callback_result_t more(AAudioStream*, void* me, void* out, int32_t n) {
        static_cast<Phone*>(me)->fill_(static_cast<float*>(out), n);
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    static void error(AAudioStream*, void* me, aaudio_result_t) { static_cast<Phone*>(me)->lost_ = true; }  // fecha-se noutro fio

    std::function<void(float*, int)> fill_;
    std::mutex m_;
    AAudioStream* stream_ = nullptr;
    std::atomic<bool> lost_{false};
};

}  // namespace studio::sound
