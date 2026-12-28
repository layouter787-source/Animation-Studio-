// Ler um vídeo do telemóvel, imagem a imagem, com o descodificador do próprio aparelho (NDK). Cada imagem que o projeto precisa fica
// guardada como fotografia: andar para trás e para a frente nos frames é imediato, e corta-se e mexe-se como qualquer desenho.
#pragma once
#include <android/bitmap.h>
#include <fcntl.h>
#include <media/NdkImageReader.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "studio_clip.hpp"
#include "studio_ear.hpp"
#include "studio_java.hpp"
#include "studio_media.hpp"
#include "studio_yuv.hpp"

namespace studio::video {

/** Guarda como JPEG, com o codificador do telemóvel. */
inline bool encode(const png::Image& img, std::vector<uint8_t>* out) {
    static constexpr int kQuality = 93;
    JNIEnv* e = java::here();
    java::Frame frame(e, 16);
    if (!frame.ok) return false;
    java::Java j{e};
    jclass bitmaps = j.cls("android/graphics/Bitmap"), configs = j.cls("android/graphics/Bitmap$Config"), formats = j.cls("android/graphics/Bitmap$CompressFormat");
    if (!j.ok) return false;
    jobject rgba = e->GetStaticObjectField(configs, e->GetStaticFieldID(configs, "ARGB_8888", "Landroid/graphics/Bitmap$Config;"));
    jobject jpeg = e->GetStaticObjectField(formats, e->GetStaticFieldID(formats, "JPEG", "Landroid/graphics/Bitmap$CompressFormat;"));
    jmethodID create = e->GetStaticMethodID(bitmaps, "createBitmap", "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;");
    if (!j.good()) return false;
    jobject b = e->CallStaticObjectMethod(bitmaps, create, img.w, img.h, rgba);
    if (!j.good() || !b) return false;
    AndroidBitmapInfo info{};
    void* at = nullptr;
    if (AndroidBitmap_getInfo(e, b, &info) != 0 || AndroidBitmap_lockPixels(e, b, &at) != 0) return false;
    for (int y = 0; y < img.h; ++y) std::memcpy(static_cast<uint8_t*>(at) + static_cast<size_t>(y) * info.stride, &img.rgba[static_cast<size_t>(y) * img.w * 4], static_cast<size_t>(img.w) * 4);
    AndroidBitmap_unlockPixels(e, b);
    jobject stream = j.make(j.cls("java/io/ByteArrayOutputStream"), "(I)V", static_cast<jint>(img.w * img.h / 4));
    const bool ok = stream && j.yes(b, "compress", "(Landroid/graphics/Bitmap$CompressFormat;ILjava/io/OutputStream;)Z", jpeg, kQuality, stream);
    jbyteArray bytes = ok ? static_cast<jbyteArray>(j.get(stream, "toByteArray", "()[B")) : nullptr;
    if (bytes) {
        out->resize(static_cast<size_t>(e->GetArrayLength(bytes)));
        e->GetByteArrayRegion(bytes, 0, static_cast<jsize>(out->size()), reinterpret_cast<jbyte*>(out->data()));
    }
    j.ok = true;
    j.run(b, "recycle", "()V");
    return bytes && !out->empty();
}

class Reel : public media::Reel, public clip::Source {
public:
    static constexpr int kSide = 2560;  // acima disto (4K) reduz-se para metade: um telemóvel não aguenta mais frame a frame

    ~Reel() override {
        if (codec_) { AMediaCodec_stop(codec_); AMediaCodec_delete(codec_); }
        if (reader_) AImageReader_delete(reader_);
        if (track_) AMediaFormat_delete(track_);
        if (from_) AMediaExtractor_delete(from_);
        if (fd_ >= 0) close(fd_);
    }
    /** Fica com o [fd]. Percorre o vídeo todo para saber o instante de cada imagem: nem todos andam certos. */
    static std::shared_ptr<media::Reel> open(int fd, const std::string& name) { return make(fd, name, ""); }
    /** Um dos nossos, ao lado do projeto. Os instantes dele leem-se uma vez só. */
    static std::shared_ptr<clip::Source> file(const std::string& path) { return make(::open(path.c_str(), O_RDONLY | O_CLOEXEC), "", path); }
    static std::shared_ptr<Reel> make(int fd, const std::string& name, const std::string& path) {
        auto r = std::make_shared<Reel>();
        r->fd_ = fd;
        r->name = name;
        struct stat st{};
        if (fd < 0 || fstat(fd, &st) != 0) return nullptr;
        r->from_ = AMediaExtractor_new();
        if (!r->from_ || AMediaExtractor_setDataSourceFd(r->from_, fd, 0, st.st_size) != AMEDIA_OK) return nullptr;
        for (size_t i = 0; i < AMediaExtractor_getTrackCount(r->from_); ++i) {
            AMediaFormat* f = AMediaExtractor_getTrackFormat(r->from_, i);
            const char* mime = nullptr;
            if (!AMediaFormat_getString(f, "mime", &mime)) mime = "";
            if (!std::strncmp(mime, "audio/", 6)) r->tuned_ = true;
            if (!r->track_ && !std::strncmp(mime, "video/", 6)) {
                r->mime_ = mime;
                r->track_ = f;
                AMediaExtractor_selectTrack(r->from_, i);
            } else AMediaFormat_delete(f);
        }
        if (!r->track_ || !AMediaFormat_getInt32(r->track_, "width", &r->codedW_) || !AMediaFormat_getInt32(r->track_, "height", &r->codedH_) || r->codedW_ < 2 || r->codedH_ < 2) return nullptr;
        if (AMediaFormat_getInt32(r->track_, "rotation-degrees", &r->turn_)) r->turn_ = ((r->turn_ % 360) + 360) % 360;
        const bool side = r->turn_ == 90 || r->turn_ == 270;
        r->k_ = 1;
        while (std::max(r->codedW_, r->codedH_) / r->k_ > kSide) r->k_ *= 2;
        r->w = (side ? r->codedH_ : r->codedW_) / r->k_;
        r->h = (side ? r->codedW_ : r->codedH_) / r->k_;
        const std::string key = path + "|" + std::to_string(static_cast<long long>(st.st_size)) + "|" + std::to_string(static_cast<long long>(st.st_mtime));
        static std::mutex m;
        static std::map<std::string, std::pair<std::vector<int64_t>, std::vector<int64_t>>> known;
        const bool had = !path.empty() && [&] { std::lock_guard<std::mutex> g(m); const auto k = known.find(key); if (k == known.end()) return false; r->times = k->second.first; r->starts_ = k->second.second; return true; }();
        if (!had) {
            for (int64_t t; (t = AMediaExtractor_getSampleTime(r->from_)) >= 0;) {
                r->times.push_back(t);
                if (AMediaExtractor_getSampleFlags(r->from_) & AMEDIAEXTRACTOR_SAMPLE_FLAG_SYNC) r->starts_.push_back(t);
                if (!AMediaExtractor_advance(r->from_)) break;
            }
            for (std::vector<int64_t>* v : {&r->times, &r->starts_}) { std::sort(v->begin(), v->end()); v->erase(std::unique(v->begin(), v->end()), v->end()); }
            if (!path.empty()) { std::lock_guard<std::mutex> g(m); known[key] = {r->times, r->starts_}; }
        }
        AMediaExtractor_seekTo(r->from_, 0, AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC);
        return r->times.empty() ? nullptr : r;
    }

    /** Onde se podem pôr ficheiros temporários. */
    static std::string& folder() { static std::string f = "/data/local/tmp"; return f; }
    bool sound(std::vector<uint8_t>* file, int64_t* late) override {
        int64_t begin = -1;  // fica assim se não houver som nenhum
        const bool ok = ear::lift(fd_, folder(), file, &begin);
        *late = ok ? begin - times[0] : begin < 0 && !tuned_ ? 0 : sound::kUnread;  // tem som e não se tirou: diz-se
        return ok;
    }
    bool load(size_t i, media::Loaded* out) override {
        if (i >= times.size() || broken_ || (!codec_ && !start())) { broken_ = true; return false; }
        return reach(times[i]) && picture(out);
    }

    // ---------- para a timeline do Studio ----------
    const std::vector<int64_t>& frames() const override { return times; }
    std::pair<int, int> size() const override { return {w, h}; }
    size_t sync(size_t i) const override {
        const auto s = std::upper_bound(starts_.begin(), starts_.end(), times[i]);
        return s == starts_.begin() ? 0 : static_cast<size_t>(std::lower_bound(times.begin(), times.end(), *(s - 1)) - times.begin());
    }
    bool shot(size_t i, clip::Shot* out) override {
        if (i >= times.size() || (!codec_ && !start())) return false;
        const size_t from = sync(i);
        if (clip::jumps(last_, i, from) && (last_ >= 0 || from > 0)) {
            AMediaExtractor_seekTo(from_, times[from], AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC);
            AMediaCodec_flush(codec_);
            fed_ = ended_ = false;
        }
        broken_ = false;
        last_ = static_cast<int64_t>(i);
        Lent lent;
        if (!reach(times[i]) || !borrow(&lent)) { last_ = static_cast<int64_t>(times.size()); return false; }  // a seguir volta-se sempre a saltar
        clip::gather(lent.p, turn_, k_, out);
        return true;
    }
    bool lift(std::vector<uint8_t>* file, int64_t* late) override { return sound(file, late); }

private:
    /** Anda para a frente até à imagem do instante [want], que fica à espera no leitor. */
    bool reach(int64_t want) {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(8);
        while (!ended_ && std::chrono::steady_clock::now() < limit) {
            feed();
            AMediaCodecBufferInfo info{};
            const ssize_t b = AMediaCodec_dequeueOutputBuffer(codec_, &info, 5000);
            if (b == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) { colours(); continue; }
            if (b < 0) { if (b != AMEDIACODEC_INFO_TRY_AGAIN_LATER && b != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) { broken_ = true; return false; } continue; }
            if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) ended_ = true;
            const bool shown = (info.size > 0 || !ended_) && info.presentationTimeUs >= want - 500;
            AMediaCodec_releaseOutputBuffer(codec_, static_cast<size_t>(b), shown);
            if (shown) return true;
        }
        return false;
    }
    bool start() {
        if (AImageReader_new(codedW_, codedH_, AIMAGE_FORMAT_YUV_420_888, 3, &reader_) != AMEDIA_OK) return false;
        ANativeWindow* window = nullptr;
        if (AImageReader_getWindow(reader_, &window) != AMEDIA_OK) return false;  // é do leitor: não se larga
        codec_ = AMediaCodec_createDecoderByType(mime_.c_str());
        if (!codec_) return false;
        AMediaFormat_setInt32(track_, "rotation-degrees", 0);  // roda-se cá, e uma só vez
        if (AMediaCodec_configure(codec_, track_, window, nullptr, 0) != AMEDIA_OK || AMediaCodec_start(codec_) != AMEDIA_OK) return false;
        colours();
        return true;
    }
    /** Que cores tem: o que o vídeo diz, ou o costume para o tamanho dele. */
    void colours() {
        AMediaFormat* now = AMediaCodec_getOutputFormat(codec_);
        int32_t v = 0;
        bt_ = std::min(codedW_, codedH_) >= 720 ? 709 : 601;
        for (AMediaFormat* f : {track_, now}) {
            if (!f) continue;
            if (AMediaFormat_getInt32(f, "color-standard", &v) && v > 0) bt_ = v == 1 ? 709 : v == 6 ? 2020 : 601;
            if (AMediaFormat_getInt32(f, "color-range", &v) && v > 0) full_ = v == 1;
        }
        if (now) AMediaFormat_delete(now);
    }
    void feed() {
        while (!fed_) {
            const ssize_t b = AMediaCodec_dequeueInputBuffer(codec_, 0);
            if (b < 0) return;
            size_t room = 0;
            uint8_t* at = AMediaCodec_getInputBuffer(codec_, static_cast<size_t>(b), &room);
            const ssize_t n = at ? AMediaExtractor_readSampleData(from_, at, room) : -1;
            if (n < 0) {
                fed_ = true;
                AMediaCodec_queueInputBuffer(codec_, static_cast<size_t>(b), 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
                return;
            }
            AMediaCodec_queueInputBuffer(codec_, static_cast<size_t>(b), 0, static_cast<size_t>(n), static_cast<uint64_t>(AMediaExtractor_getSampleTime(from_)), 0);
            AMediaExtractor_advance(from_);
        }
    }
    /** Uma imagem emprestada pelo leitor: devolve-se ao acabar. */
    struct Lent { AImage* image = nullptr; yuv::Picture p; ~Lent() { if (image) AImage_delete(image); } };
    bool borrow(Lent* lent) {
        AImage*& image = lent->image;
        for (int i = 0; i < 1000 && AImageReader_acquireNextImage(reader_, &image) != AMEDIA_OK; ++i) { image = nullptr; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
        if (!image) { broken_ = true; return false; }
        yuv::Picture& p = lent->p;
        yuv::Plane* const planes[3] = {&p.y, &p.u, &p.v};
        for (int i = 0; i < 3; ++i) {
            uint8_t* at = nullptr;
            int length = 0;
            if (AImage_getPlaneData(image, i, &at, &length) != AMEDIA_OK || AImage_getPlaneRowStride(image, i, &planes[i]->row) != AMEDIA_OK ||
                AImage_getPlanePixelStride(image, i, &planes[i]->pixel) != AMEDIA_OK || !at) return false;
            planes[i]->at = at;
        }
        int32_t w = 0, h = 0;
        AImage_getWidth(image, &w); AImage_getHeight(image, &h);
        AImageCropRect crop{0, 0, w, h};
        AImage_getCropRect(image, &crop);
        if (crop.right > crop.left && crop.bottom > crop.top) { p.x0 = std::max(0, crop.left); p.y0 = std::max(0, crop.top); w = std::min(w, crop.right); h = std::min(h, crop.bottom); }
        p.w = std::min(w - p.x0, codedW_); p.h = std::min(h - p.y0, codedH_);
        if (p.w < 1 || p.h < 1) return false;
        p.bt = bt_; p.full = full_;
        return true;
    }
    bool picture(media::Loaded* out) {
        Lent lent;
        if (!borrow(&lent)) return false;
        yuv::toRgba(lent.p, turn_, &out->img);
        if (k_ > 1) out->img = photo::reduced(out->img, std::max(out->img.w, out->img.h) / k_);
        out->w = out->img.w; out->h = out->img.h;
        return encode(out->img, &out->file);
    }

    int fd_ = -1, k_ = 1, bt_ = 709;
    int32_t codedW_ = 0, codedH_ = 0, turn_ = 0;
    bool full_ = false, fed_ = false, ended_ = false, broken_ = false;
    bool tuned_ = false;  // o ficheiro diz que tem som
    std::string mime_;
    std::vector<int64_t> starts_;  // os instantes por onde se pode começar
    int64_t last_ = -1;            // a última imagem que se leu para a timeline
    AMediaExtractor* from_ = nullptr;
    AMediaFormat* track_ = nullptr;
    AMediaCodec* codec_ = nullptr;
    AImageReader* reader_ = nullptr;
};

}  // namespace studio::video
