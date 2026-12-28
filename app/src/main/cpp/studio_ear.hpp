// Os sons comprimidos, com os codificadores do próprio telemóvel (NDK): abrir MP3, AAC, OGG, FLAC..., tirar o som de um vídeo, e fazer o AAC do
// vídeo que se exporta.
#pragma once
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaDataSource.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaMuxer.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "studio_sound.hpp"

namespace studio::ear {

/**
 * A pista de som de um bocado de um ficheiro aberto. Outro pode estar a ler o mesmo ficheiro (as imagens de um vídeo), por isso nunca se mexe na posição
 * de [fd]. Por ordem: o ficheiro aberto outra vez, pelo mesmo caminho das imagens; lido aos bocados por nós; e uma cópia, se nem assim.
 */
class Track {
public:
    ~Track() { drop(); }
    bool open(int fd, int64_t off, int64_t len, const std::string& folder = "") {
        if (fd < 0 || len <= 0) return false;
        const std::string same = "/proc/self/fd/" + std::to_string(fd);
        own_ = ::open(same.c_str(), O_RDONLY | O_CLOEXEC);
        if (plain(own_, off, len)) return true;
        drop();
        if (pieces(fd, off, len)) return true;
        drop();
        if (folder.empty() || len > kCopied) return false;
        std::string name = folder + "/copia-XXXXXX";
        own_ = ::mkstemp(&name[0]);
        if (own_ < 0) return false;
        ::unlink(name.c_str());
        std::vector<uint8_t> some(1 << 18);
        for (int64_t at = 0; at < len;) {
            const ssize_t n = ::pread64(fd, some.data(), static_cast<size_t>(std::min<int64_t>(static_cast<int64_t>(some.size()), len - at)), off + at);
            if (n <= 0 || ::write(own_, some.data(), static_cast<size_t>(n)) != n) return false;
            at += n;
        }
        return plain(own_, 0, len);
    }
    AMediaExtractor* from = nullptr;
    AMediaFormat* format = nullptr;
    std::string mime;

private:
    static constexpr int64_t kCopied = int64_t{1} << 30;
    void drop() {
        if (format) AMediaFormat_delete(format);
        if (from) AMediaExtractor_delete(from);
        if (source_) AMediaDataSource_delete(source_);
        if (own_ >= 0) close(own_);
        format = nullptr; from = nullptr; source_ = nullptr; own_ = -1;
    }
    bool plain(int fd, int64_t off, int64_t len) {
        from = fd >= 0 ? AMediaExtractor_new() : nullptr;
        return from && AMediaExtractor_setDataSourceFd(from, fd, off, len) == AMEDIA_OK && choose();
    }
    bool pieces(int fd, int64_t off, int64_t len) {
        fd_ = fd; off_ = off; len_ = len;
        source_ = AMediaDataSource_new();
        from = AMediaExtractor_new();
        if (!source_ || !from) return false;
        AMediaDataSource_setUserdata(source_, this);
        AMediaDataSource_setReadAt(source_, [](void* me, off64_t at, void* to, size_t n) -> ssize_t {
            const Track& t = *static_cast<Track*>(me);
            if (n == 0) return 0;
            if (at < 0 || at >= t.len_) return -1;
            const ssize_t got = ::pread64(t.fd_, to, static_cast<size_t>(std::min<int64_t>(static_cast<int64_t>(n), t.len_ - at)), t.off_ + at);
            return got > 0 ? got : -1;
        });
        AMediaDataSource_setGetSize(source_, [](void* me) -> ssize_t { return static_cast<ssize_t>(static_cast<Track*>(me)->len_); });
        AMediaDataSource_setClose(source_, [](void*) {});
        return AMediaExtractor_setDataSourceCustom(from, source_) == AMEDIA_OK && choose();
    }
    /** A primeira pista de som. */
    bool choose() {
        for (size_t i = 0; i < AMediaExtractor_getTrackCount(from) && !format; ++i) {
            AMediaFormat* f = AMediaExtractor_getTrackFormat(from, i);
            const char* m = nullptr;
            if (AMediaFormat_getString(f, "mime", &m) && !std::strncmp(m, "audio/", 6)) {
                mime = m;
                format = f;
                AMediaExtractor_selectTrack(from, i);
            } else AMediaFormat_delete(f);
        }
        return format != nullptr;
    }
    AMediaDataSource* source_ = nullptr;
    int fd_ = -1, own_ = -1;
    int64_t off_ = 0, len_ = 0;
};

/** Abre a pista toda, do princípio ao fim. */
inline bool decode(Track& t, const sound::Take& take) {
    struct Codec { AMediaCodec* c; ~Codec() { if (c) { AMediaCodec_stop(c); AMediaCodec_delete(c); } } } codec{AMediaCodec_createDecoderByType(t.mime.c_str())};
    if (!codec.c || AMediaCodec_configure(codec.c, t.format, nullptr, nullptr, 0) != AMEDIA_OK || AMediaCodec_start(codec.c) != AMEDIA_OK) return false;
    int32_t rate = 0, channels = 0, kind = 2;  // 2 = 16 bits, 4 = vírgula flutuante
    const auto look = [&](AMediaFormat* f) {
        if (!f) return;
        int32_t v = 0;
        if (AMediaFormat_getInt32(f, "sample-rate", &v) && v > 0) rate = v;
        if (AMediaFormat_getInt32(f, "channel-count", &v) && v > 0) channels = v;
        if (AMediaFormat_getInt32(f, "pcm-encoding", &v)) kind = v;
    };
    look(t.format);
    kind = 2;
    std::vector<int16_t> pcm;
    bool fed = false, any = false;
    auto last = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - last < std::chrono::seconds(8)) {
        for (ssize_t b; !fed && (b = AMediaCodec_dequeueInputBuffer(codec.c, 0)) >= 0;) {
            size_t room = 0;
            uint8_t* at = AMediaCodec_getInputBuffer(codec.c, static_cast<size_t>(b), &room);
            const ssize_t n = at ? AMediaExtractor_readSampleData(t.from, at, room) : -1;
            const int64_t when = std::max<int64_t>(0, AMediaExtractor_getSampleTime(t.from));
            fed = n < 0;
            AMediaCodec_queueInputBuffer(codec.c, static_cast<size_t>(b), 0, fed ? 0 : static_cast<size_t>(n), static_cast<uint64_t>(when), fed ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0);
            if (!fed) AMediaExtractor_advance(t.from);
        }
        AMediaCodecBufferInfo info{};
        const ssize_t b = AMediaCodec_dequeueOutputBuffer(codec.c, &info, 5000);
        if (b == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            AMediaFormat* f = AMediaCodec_getOutputFormat(codec.c);
            look(f);
            if (f) AMediaFormat_delete(f);
            continue;
        }
        if (b == AMEDIACODEC_INFO_TRY_AGAIN_LATER || b == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
        if (b < 0) return any;
        last = std::chrono::steady_clock::now();
        size_t room = 0;
        const uint8_t* at = AMediaCodec_getOutputBuffer(codec.c, static_cast<size_t>(b), &room);
        bool on = true;
        if (at && info.size > 0 && rate > 0 && channels > 0 && (kind == 2 || kind == 4)) {
            const size_t each = kind == 4 ? 4 : 2, n = static_cast<size_t>(info.size) / each;
            pcm.resize(n);
            if (kind == 2) std::memcpy(pcm.data(), at + info.offset, n * 2);
            else for (size_t i = 0; i < n; ++i) {
                float v;
                std::memcpy(&v, at + info.offset + i * 4, 4);
                pcm[i] = static_cast<int16_t>(std::max(-32768.f, std::min(32767.f, v * 32768.f)));
            }
            on = take(pcm.data(), n / static_cast<size_t>(channels), channels, rate);
            any = true;
        }
        AMediaCodec_releaseOutputBuffer(codec.c, static_cast<size_t>(b), false);
        if (!on || (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)) return any;
    }
    return any;
}

/** O que [sound::others] pede. */
inline bool open(const sound::Raw& raw, const sound::Take& take) {
    Track t;
    return t.open(raw.fd, raw.off, raw.len) && decode(t, take);
}

/** Há som neste ficheiro? */
inline bool hears(const std::string& path) {
    struct Fd { int n; ~Fd() { if (n >= 0) close(n); } } fd{::open(path.c_str(), O_RDONLY | O_CLOEXEC)};
    struct stat st{};
    Track t;
    return fd.n >= 0 && fstat(fd.n, &st) == 0 && t.open(fd.n, 0, st.st_size);
}

/** O som de um vídeo, num ficheiro só dele: AAC passa tal como está; o que não cabe num MP4 abre-se e fica em WAV. [begin]: quando começa. */
inline bool lift(int video, const std::string& folder, std::vector<uint8_t>* file, int64_t* begin) {
    struct stat st{};
    Track t;
    if (video < 0 || fstat(video, &st) != 0 || !t.open(video, 0, st.st_size, folder)) return false;
    *begin = std::max<int64_t>(0, AMediaExtractor_getSampleTime(t.from));
    file->clear();
    if (t.mime == "audio/mp4a-latm") {
        std::string name = folder + "/faixa-XXXXXX";
        struct Fd { int n; ~Fd() { if (n >= 0) close(n); } } fd{::mkstemp(&name[0])};
        if (fd.n < 0) return false;
        ::unlink(name.c_str());
        struct Mux { AMediaMuxer* m; ~Mux() { if (m) AMediaMuxer_delete(m); } } mux{AMediaMuxer_new(fd.n, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4)};
        const ssize_t track = mux.m ? AMediaMuxer_addTrack(mux.m, t.format) : -1;
        bool ok = track >= 0 && AMediaMuxer_start(mux.m) == AMEDIA_OK;
        std::vector<uint8_t> part(1 << 20);
        while (ok) {
            const ssize_t n = AMediaExtractor_readSampleData(t.from, part.data(), part.size());
            if (n < 0) break;
            AMediaCodecBufferInfo info{0, static_cast<int32_t>(n), std::max<int64_t>(0, AMediaExtractor_getSampleTime(t.from) - *begin), 1};
            ok = AMediaMuxer_writeSampleData(mux.m, static_cast<size_t>(track), part.data(), &info) == AMEDIA_OK;
            if (!AMediaExtractor_advance(t.from)) break;
        }
        ok = ok && AMediaMuxer_stop(mux.m) == AMEDIA_OK && fstat(fd.n, &st) == 0 && st.st_size > 0;
        if (ok) {
            file->resize(static_cast<size_t>(st.st_size));
            for (size_t at = 0; ok && at < file->size();) { const ssize_t n = ::pread(fd.n, file->data() + at, file->size() - at, static_cast<off_t>(at)); ok = n > 0; at += ok ? static_cast<size_t>(n) : 0; }
        }
        if (ok) return true;
        AMediaExtractor_seekTo(t.from, 0, AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC);
    }
    static constexpr size_t kMost = size_t{120} << 20;
    file->assign(44, 0);
    int rate = 0, channels = 0;
    if (!decode(t, [&](const int16_t* s, size_t n, int c, int r) {
            if (!rate) { rate = r; channels = c; }
            if (r != rate || c != channels || file->size() > kMost) return false;
            const uint8_t* const b = reinterpret_cast<const uint8_t*>(s);
            file->insert(file->end(), b, b + n * static_cast<size_t>(c) * 2);
            return true;
        }) || file->size() <= 44) { file->clear(); return false; }
    const auto put = [&](size_t at, uint32_t v, int k) { for (int i = 0; i < k; ++i) (*file)[at + static_cast<size_t>(i)] = static_cast<uint8_t>(v >> (8 * i)); };
    const uint32_t bytes = static_cast<uint32_t>(file->size() - 44);
    std::memcpy(file->data(), "RIFF....WAVEfmt ", 16);
    std::memcpy(file->data() + 36, "data", 4);
    put(4, 36 + bytes, 4); put(16, 16, 4); put(20, 1, 2); put(22, static_cast<uint32_t>(channels), 2); put(24, static_cast<uint32_t>(rate), 4);
    put(28, static_cast<uint32_t>(rate * channels * 2), 4); put(32, static_cast<uint32_t>(channels * 2), 2); put(34, 16, 2); put(40, bytes, 4);
    return true;
}

/** O som do vídeo que se exporta, em AAC, feito a par das imagens. */
class Voice {
public:
    struct Packet { std::vector<uint8_t> bytes; int64_t when; uint32_t flags; };
    ~Voice() {
        if (codec_) { AMediaCodec_stop(codec_); AMediaCodec_delete(codec_); }
        if (format) AMediaFormat_delete(format);
    }
    bool open(std::shared_ptr<const sound::Mix> mix, int64_t length) {
        mix_ = std::move(mix);
        length_ = length;
        codec_ = AMediaCodec_createEncoderByType("audio/mp4a-latm");
        if (!codec_) return false;
        AMediaFormat* f = AMediaFormat_new();
        AMediaFormat_setString(f, "mime", "audio/mp4a-latm");
        AMediaFormat_setInt32(f, "sample-rate", static_cast<int32_t>(sound::kRate));
        AMediaFormat_setInt32(f, "channel-count", 2);
        AMediaFormat_setInt32(f, "bitrate", 192000);
        AMediaFormat_setInt32(f, "aac-profile", 2);
        AMediaFormat_setInt32(f, "max-input-size", kPart * 4);
        const bool ok = AMediaCodec_configure(codec_, f, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) == AMEDIA_OK;
        AMediaFormat_delete(f);
        if (!ok || AMediaCodec_start(codec_) != AMEDIA_OK) return false;
        // o ficheiro só começa depois de se saber como é o som
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(8);
        while (!format && std::chrono::steady_clock::now() < limit) if (!feed(length_) || !drain(5000)) return false;
        return format != nullptr;
    }
    /** Faz o som até [sample] (o fim, se for o fim). */
    bool upTo(int64_t sample) {
        const bool end = sample >= length_;
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (end ? !ended_ : fed_ < sample) {
            if (std::chrono::steady_clock::now() > limit || !feed(sample) || !drain(2000)) return false;
        }
        return true;
    }
    AMediaFormat* format = nullptr;
    std::deque<Packet> ready;

private:
    static constexpr int kPart = 1024;
    bool feed(int64_t to) {
        while (!closed_ && (fed_ < to || fed_ >= length_)) {
            const ssize_t b = AMediaCodec_dequeueInputBuffer(codec_, 0);
            if (b == AMEDIACODEC_INFO_TRY_AGAIN_LATER) return true;
            size_t room = 0;
            uint8_t* at = b >= 0 ? AMediaCodec_getInputBuffer(codec_, static_cast<size_t>(b), &room) : nullptr;
            if (!at) return false;
            const int n = static_cast<int>(std::min<int64_t>({length_ - fed_, static_cast<int64_t>(room / 4), kPart}));
            part_.resize(static_cast<size_t>(std::max(0, n)) * 2);
            if (n > 0) { mix_->take(fed_, n, part_.data()); std::memcpy(at, part_.data(), part_.size() * 2); }
            closed_ = n <= 0;
            if (AMediaCodec_queueInputBuffer(codec_, static_cast<size_t>(b), 0, part_.size() * 2, static_cast<uint64_t>(fed_ * 1000000 / sound::kRate), closed_ ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0) != AMEDIA_OK) return false;
            fed_ += std::max(0, n);
        }
        return true;
    }
    bool drain(int64_t us) {
        while (!ended_) {
            AMediaCodecBufferInfo info{};
            const ssize_t b = AMediaCodec_dequeueOutputBuffer(codec_, &info, us);
            if (b == AMEDIACODEC_INFO_TRY_AGAIN_LATER) return true;
            if (b == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
            if (b == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) { if (!format) format = AMediaCodec_getOutputFormat(codec_); continue; }
            if (b < 0) return false;
            size_t room = 0;
            const uint8_t* at = AMediaCodec_getOutputBuffer(codec_, static_cast<size_t>(b), &room);
            if (at && info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) {
                last_ = std::max(last_ + 1, info.presentationTimeUs);
                ready.push_back({std::vector<uint8_t>(at + info.offset, at + info.offset + info.size), last_, info.flags & ~static_cast<uint32_t>(AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)});
            }
            ended_ = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
            AMediaCodec_releaseOutputBuffer(codec_, static_cast<size_t>(b), false);
        }
        return true;
    }
    std::shared_ptr<const sound::Mix> mix_;
    AMediaCodec* codec_ = nullptr;
    int64_t length_ = 0, fed_ = 0, last_ = -1;
    bool closed_ = false, ended_ = false;
    std::vector<int16_t> part_;
};

}  // namespace studio::ear
