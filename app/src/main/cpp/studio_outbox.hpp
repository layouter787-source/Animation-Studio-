// O que se exporta, no telemóvel: fazer o MP4 com o codificador do aparelho (NDK), pôr o ficheiro onde a pessoa o encontra (galeria ou
// Transferências, pelo MediaStore) e mandá-lo para outra app.
#pragma once
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "studio_ear.hpp"
#include "studio_export.hpp"
#include "studio_gallery.hpp"
#include "studio_java.hpp"
#include "studio_video.hpp"
#include "studio_yuv.hpp"
#include "studio_zip.hpp"

namespace studio::outbox {

/** Um MP4 (H.264) em [path]. */
class Encoder {
public:
    /** Como o codificador quer as cores: intercaladas (o mais comum) ou em três planos. */
    enum Order : int32_t { Mixed = 21, Planes = 19 };

    ~Encoder() { drop(); }
    /** O som que vai com as imagens. Antes de [open]. */
    bool voice(std::shared_ptr<const sound::Mix> mix, int64_t length) {
        voice_ = std::make_unique<ear::Voice>();
        return voice_->open(std::move(mix), length);
    }
    bool open(const std::string& path, int w, int h, int fps, Order order) {
        w_ = w; h_ = h; fps_ = std::max(1, fps); order_ = order;
        fd_ = ::open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (fd_ < 0) return false;
        muxer_ = AMediaMuxer_new(fd_, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);
        codec_ = AMediaCodec_createEncoderByType("video/avc");
        if (!muxer_ || !codec_) return false;
        // linhas finas e cores lisas: precisa de folga para não ficarem com sujidade à volta
        const int64_t rate = std::clamp<int64_t>(static_cast<int64_t>(w) * h * std::max(12, fps_) / 4, 4000000, 20000000);
        AMediaFormat* f = AMediaFormat_new();
        AMediaFormat_setString(f, "mime", "video/avc");
        AMediaFormat_setInt32(f, "width", w);
        AMediaFormat_setInt32(f, "height", h);
        AMediaFormat_setInt32(f, "frame-rate", fps_);
        AMediaFormat_setInt32(f, "bitrate", static_cast<int32_t>(rate));
        AMediaFormat_setInt32(f, "i-frame-interval", 1);
        AMediaFormat_setInt32(f, "color-format", order);
        AMediaFormat_setInt32(f, "color-standard", bt() == 709 ? 1 : 2);
        AMediaFormat_setInt32(f, "color-range", 2);
        AMediaFormat_setInt32(f, "color-transfer", 3);
        const bool ok = AMediaCodec_configure(codec_, f, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) == AMEDIA_OK;
        AMediaFormat_delete(f);
        if (!ok || AMediaCodec_start(codec_) != AMEDIA_OK) return false;
        row_ = w; rows_ = h;
        if (AMediaFormat* in = AMediaCodec_getInputFormat(codec_)) {  // a folga que ele quer no fim de cada linha e da imagem
            int32_t v = 0;
            if (AMediaFormat_getInt32(in, "stride", &v) && v >= w) row_ = v;
            if (AMediaFormat_getInt32(in, "slice-height", &v) && v >= h) rows_ = v;
            AMediaFormat_delete(in);
        }
        return true;
    }
    bool frame(const std::vector<uint8_t>& rgba, int hold) {
        if (rgba.size() != static_cast<size_t>(w_) * h_ * 4) return false;
        const size_t light = static_cast<size_t>(row_) * rows_;
        picture_.assign(light * 3 / 2, 128);
        yuv::Target t;
        t.y = picture_.data(); t.row = row_;
        if (order_ == Mixed) { t.u = t.y + light; t.v = t.u + 1; t.colourRow = row_; t.pixel = 2; }
        else { t.colourRow = row_ / 2; t.u = t.y + light; t.v = t.u + static_cast<size_t>(row_ / 2) * (rows_ / 2); t.pixel = 1; }
        yuv::fromRgba(rgba.data(), w_, h_, bt(), t);
        for (int i = 0; i < hold; ++i) if (!feed(picture_.data(), picture_.size(), 0)) return false;
        return speak(false);
    }
    bool finish() {
        if (!feed(nullptr, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)) return false;
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (!ended_ && std::chrono::steady_clock::now() < limit) if (!drain(10000)) return false;
        const bool ok = ended_ && track_ >= 0 && speak(true) && AMediaMuxer_stop(muxer_) == AMEDIA_OK;
        track_ = -1;
        drop();
        return ok;
    }

private:
    /** Junta ao ficheiro o som que acompanha as imagens já feitas (ou o que falta). */
    bool speak(bool end) {
        if (!voice_) return true;
        if (!voice_->upTo(end ? INT64_MAX : sound::atFrame(sent_, fps_))) return false;
        for (; track_ >= 0 && !voice_->ready.empty(); voice_->ready.pop_front()) {
            const ear::Voice::Packet& p = voice_->ready.front();
            const AMediaCodecBufferInfo info{0, static_cast<int32_t>(p.bytes.size()), p.when, p.flags};
            if (AMediaMuxer_writeSampleData(muxer_, static_cast<size_t>(heard_), p.bytes.data(), &info) != AMEDIA_OK) return false;
        }
        return true;
    }
    int bt() const { return std::min(w_, h_) >= 720 ? 709 : 601; }
    bool feed(const uint8_t* data, size_t n, uint32_t flags) {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (std::chrono::steady_clock::now() < limit) {
            if (!drain(0)) return false;
            const ssize_t b = AMediaCodec_dequeueInputBuffer(codec_, 5000);
            if (b < 0) continue;
            size_t room = 0;
            uint8_t* at = AMediaCodec_getInputBuffer(codec_, static_cast<size_t>(b), &room);
            if (!at || n > room) return false;
            if (n) std::memcpy(at, data, n);
            const uint64_t when = static_cast<uint64_t>(sent_++) * 1000000 / static_cast<uint64_t>(fps_);
            return AMediaCodec_queueInputBuffer(codec_, static_cast<size_t>(b), 0, n, when, flags) == AMEDIA_OK;
        }
        return false;
    }
    /** Leva para o ficheiro o que já está pronto. */
    bool drain(int64_t us) {
        for (;;) {
            AMediaCodecBufferInfo info{};
            const ssize_t b = AMediaCodec_dequeueOutputBuffer(codec_, &info, us);
            if (b == AMEDIACODEC_INFO_TRY_AGAIN_LATER) return true;
            if (b == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
            if (b == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                if (track_ >= 0) return false;
                AMediaFormat* f = AMediaCodec_getOutputFormat(codec_);
                track_ = AMediaMuxer_addTrack(muxer_, f);
                AMediaFormat_delete(f);
                if (voice_ && (heard_ = AMediaMuxer_addTrack(muxer_, voice_->format)) < 0) return false;
                if (track_ < 0 || AMediaMuxer_start(muxer_) != AMEDIA_OK) return false;
                continue;
            }
            if (b < 0) return false;
            size_t room = 0;
            const uint8_t* at = AMediaCodec_getOutputBuffer(codec_, static_cast<size_t>(b), &room);
            bool ok = true;
            if (at && info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) ok = track_ >= 0 && AMediaMuxer_writeSampleData(muxer_, static_cast<size_t>(track_), at, &info) == AMEDIA_OK;
            if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) ended_ = true;
            AMediaCodec_releaseOutputBuffer(codec_, static_cast<size_t>(b), false);
            if (!ok || ended_) return ok;
        }
    }
    void drop() {
        if (codec_) { AMediaCodec_stop(codec_); AMediaCodec_delete(codec_); codec_ = nullptr; }
        if (muxer_) { AMediaMuxer_delete(muxer_); muxer_ = nullptr; }
        if (fd_ >= 0) { close(fd_); fd_ = -1; }
    }

    int w_ = 0, h_ = 0, fps_ = 12, row_ = 0, rows_ = 0, fd_ = -1;
    Order order_ = Mixed;
    int64_t sent_ = 0;
    ssize_t track_ = -1, heard_ = -1;
    std::unique_ptr<ear::Voice> voice_;
    bool ended_ = false;
    std::vector<uint8_t> picture_;
    AMediaCodec* codec_ = nullptr;
    AMediaMuxer* muxer_ = nullptr;
};

/** Faz o vídeo em [path] e no fim chama [done] com ele pronto. */
class Film : public out::Sink {
public:
    Film(std::string path, std::function<bool()> done) : path_(std::move(path)), done_(std::move(done)) {}
    ~Film() override { encoder_.reset(); std::remove(path_.c_str()); }

    /** Os telemóveis não se entendem na ordem das cores: faz-se um vídeo pequeno de prova, lê-se, e fica a ordem que deu certo. */
    void sound(std::shared_ptr<const sound::Mix> mix, int64_t length) override { mix_ = std::move(mix); length_ = length; }
    bool start(int w, int h, int fps) override {
        for (const Encoder::Order order : {Encoder::Mixed, Encoder::Planes}) {
            if (!proves(w, h, order)) continue;
            encoder_ = std::make_unique<Encoder>();
            return (!mix_ || encoder_->voice(mix_, length_)) && encoder_->open(path_, w, h, fps, order);
        }
        return false;
    }
    bool frame(const std::vector<uint8_t>& rgba, int hold) override { return encoder_->frame(rgba, hold); }
    bool finish() override { return encoder_->finish() && done_(); }

private:
    bool proves(int w, int h, Encoder::Order order) {
        static constexpr uint8_t kColours[4][3] = {{220, 30, 30}, {30, 200, 40}, {40, 50, 220}, {250, 250, 250}};
        const std::string path = path_ + ".prova";
        const auto quarter = [&](int x, int y) { return kColours[(y * 2 >= h ? 2 : 0) + (x * 2 >= w ? 1 : 0)]; };
        std::vector<uint8_t> rgba(static_cast<size_t>(w) * h * 4, 255);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) std::memcpy(&rgba[(static_cast<size_t>(y) * w + x) * 4], quarter(x, y), 3);
        bool ok = false;
        {
            Encoder e;
            ok = e.open(path, w, h, 24, order) && e.frame(rgba, 3) && e.finish();
        }
        if (ok) {
            const std::shared_ptr<media::Reel> r = video::Reel::open(::open(path.c_str(), O_RDONLY | O_CLOEXEC), "");
            media::Loaded l;
            ok = r && r->times.size() == 3 && r->load(0, &l) && l.w == w && l.h == h;
            // cada quarto, no meio e junto às beiras (uma linha com a largura errada nota-se em baixo)
            for (int i = 0; ok && i < 64; ++i) {
                const int x = (2 * (i % 8) + 1) * w / 16, y = (2 * (i / 8) + 1) * h / 16;
                const uint8_t* p = &l.img.rgba[(static_cast<size_t>(y) * w + x) * 4];
                for (int k = 0; k < 3; ++k) ok = ok && std::abs(p[k] - quarter(x, y)[k]) < 40;
            }
        }
        std::remove(path.c_str());
        return ok;
    }

    std::string path_;
    std::function<bool()> done_;
    std::unique_ptr<Encoder> encoder_;
    std::shared_ptr<const sound::Mix> mix_;
    int64_t length_ = 0;
};

class Outbox : public out::Device {
public:
    void start(ANativeActivity* activity, gallery::Gallery* gallery) {
        activity_ = activity;
        gallery_ = gallery;
        folder_ = std::string(activity->internalDataPath) + "/exportados";
        mkdir(folder_.c_str(), 0700);
        for (const char* left : {"/video.mp4", "/video.mp4.prova", "/projeto.zip", "/imagem.gif", "/foto.png", "/foto.jpg", "/frames.zip"}) std::remove((folder_ + left).c_str());  // de uma vez que não acabou
    }
    bool ready() override {
        if (activity_->sdkVersion >= 29 || gallery_->allowed()) return true;  // desde o Android 10 não é preciso autorização para guardar
        gallery_->ask();
        return false;
    }
    std::unique_ptr<out::Sink> film(const std::string& name) override {
        const std::string path = folder_ + "/video.mp4";
        return std::make_unique<Film>(path, [this, path, name] { return keep(path, name + ".mp4"); });
    }
    bool project(const std::string& file, const std::string& name) override {
        const std::string path = folder_ + "/projeto.zip";
        std::vector<std::pair<std::string, std::string>> all{{media::ZipReel::kProject, file}};
        const std::string folder = clip::folderOf(file);
        for (const std::string& v : clip::filesIn(folder)) all.push_back({v, folder + v});
        const bool ok = zip::pack(path, all) && keep(path, name + ".zip");
        std::remove(path.c_str());
        return ok;
    }
    std::string room() override { return folder_; }
    /** Na galeria (Filmes ou Imagens) ou nas Transferências, sempre na pasta Animation Studio. */
    bool keep(const std::string& path, const std::string& name) override {
        const std::string end = name.substr(std::min(name.size(), name.rfind('.')));
        const bool film = end == ".mp4", picture = end == ".gif" || end == ".png" || end == ".jpg", solid = end == ".glb";
        JNIEnv* e = java::here();
        java::Frame frame(e, 64);
        if (!frame.ok) return false;
        java::Java j{e};
        const std::string mime = film ? "video/mp4" : end == ".png" ? "image/png" : end == ".jpg" ? "image/jpeg" : picture ? "image/gif" : solid ? "model/gltf-binary" : end == ".zip" || end == ".studio" ? "application/zip" : "application/octet-stream", where = std::string(film ? "Movies" : picture ? "Pictures" : "Download") + "/Animation Studio";
        const bool modern = activity_->sdkVersion >= 29;
        jobject r = j.get(activity_->clazz, "getContentResolver", "()Landroid/content/ContentResolver;");
        jobject values = j.make(j.cls("android/content/ContentValues"), "()V");
        put(j, values, "_display_name", name);
        put(j, values, "mime_type", mime);
        if (modern) {
            put(j, values, "relative_path", where);
            put(j, values, "is_pending", "1");
        } else {  // antes do Android 10 escreve-se o ficheiro e depois diz-se à galeria que existe
            const std::string folder = "/storage/emulated/0/" + where;
            mkdir(folder.substr(0, folder.rfind('/')).c_str(), 0770);
            mkdir(folder.c_str(), 0770);
            const size_t dot = name.rfind('.');
            std::string file = folder + "/" + name;
            for (int n = 1; access(file.c_str(), F_OK) == 0; ++n) file = folder + "/" + name.substr(0, dot) + " (" + std::to_string(n) + ")" + name.substr(dot);
            const int to = ::open(file.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0660);
            if (to < 0) return false;
            const bool ok = copy(path, to);
            if (close(to) != 0 || !ok) { std::remove(file.c_str()); return false; }
            put(j, values, "_data", file);
        }
        jobject into = gallery::parse(j, film ? "content://media/external/video/media" : picture ? "content://media/external/images/media" : modern ? "content://media/external/downloads" : "content://media/external/file");
        jobject uri = j.get(r, "insert", "(Landroid/net/Uri;Landroid/content/ContentValues;)Landroid/net/Uri;", into, values);
        if (!j.ok || !uri) return false;
        if (modern) {
            const int to = gallery::descriptor(j, activity_->clazz, uri, "w");
            bool ok = to >= 0 && copy(path, to);
            if (to >= 0 && close(to) != 0) ok = false;
            jobject ready = j.make(j.cls("android/content/ContentValues"), "()V");
            put(j, ready, "is_pending", "0");
            if (ok) ok = j.num(r, "update", "(Landroid/net/Uri;Landroid/content/ContentValues;Ljava/lang/String;[Ljava/lang/String;)I", uri, ready, static_cast<jobject>(nullptr), static_cast<jobject>(nullptr)) > 0;
            if (!ok) {
                j.ok = true;
                j.num(r, "delete", "(Landroid/net/Uri;Ljava/lang/String;[Ljava/lang/String;)I", uri, static_cast<jobject>(nullptr), static_cast<jobject>(nullptr));
                return false;
            }
        }
        return true;
    }

private:
    static bool copy(const std::string& path, int to) {
        const int in = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        const bool ok = in >= 0 && gallery::pour(in, to);
        if (in >= 0) close(in);
        return ok;
    }
    static bool put(java::Java& j, jobject values, const char* key, const std::string& value) {
        j.run(values, "put", "(Ljava/lang/String;Ljava/lang/String;)V", j.e->NewStringUTF(key), text(j, value));
        return j.ok;
    }
    /** Um texto qualquer em UTF-8 (NewStringUTF não aceita todos). */
    static jstring text(java::Java& j, const std::string& s) {
        jbyteArray b = j.e->NewByteArray(static_cast<jsize>(s.size()));
        if (!b) { j.good(); return nullptr; }
        j.e->SetByteArrayRegion(b, 0, static_cast<jsize>(s.size()), reinterpret_cast<const jbyte*>(s.data()));
        return static_cast<jstring>(j.make(j.cls("java/lang/String"), "([BLjava/lang/String;)V", b, j.e->NewStringUTF("UTF-8")));
    }
    ANativeActivity* activity_ = nullptr;
    gallery::Gallery* gallery_ = nullptr;
    std::string folder_;
};

}  // namespace studio::outbox
