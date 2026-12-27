// As imagens do telemóvel. Uma NativeActivity não recebe a resposta do seletor do Android, por isso a galeria é nossa: lê-se a lista
// (MediaStore) por JNI, com a autorização da pessoa. Tudo num fio à parte; só o pedido de autorização corre no fio da interface.
// Também abre os formatos que não são PNG (JPEG, WebP, HEIC), com o descodificador do telemóvel.
#pragma once
#include <android/bitmap.h>
#include <android/native_activity.h>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "studio_java.hpp"
#include "studio_media.hpp"

namespace studio::gallery {

/** Copia os píxeis de um Bitmap. */
inline bool pixels(JNIEnv* e, jobject bitmap, int* w, int* h, std::vector<uint8_t>* rgba) {
    AndroidBitmapInfo info{};
    void* at = nullptr;
    if (!bitmap || AndroidBitmap_getInfo(e, bitmap, &info) != 0 || info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || info.width < 1 || info.height < 1) return false;
    if (AndroidBitmap_lockPixels(e, bitmap, &at) != 0) return false;
    *w = static_cast<int>(info.width); *h = static_cast<int>(info.height);
    rgba->resize(static_cast<size_t>(info.width) * info.height * 4);
    for (uint32_t y = 0; y < info.height; ++y)
        std::memcpy(&(*rgba)[static_cast<size_t>(y) * info.width * 4], static_cast<const uint8_t*>(at) + static_cast<size_t>(y) * info.stride, static_cast<size_t>(info.width) * 4);
    AndroidBitmap_unlockPixels(e, bitmap);
    return true;
}

/** Abre JPEG, WebP, HEIC... Uma fotografia enorme abre-se reduzida (o ficheiro guardado continua inteiro). */
inline bool decode(const uint8_t* data, size_t n, png::Image* img) {
    static constexpr int kSide = 4096, kPixels = 9000000;
    JNIEnv* e = java::here();
    java::Frame frame(e, 24);
    if (!frame.ok || n > 0x7FFFFFFF) return false;
    java::Java j{e};
    jclass factory = j.cls("android/graphics/BitmapFactory"), options = j.cls("android/graphics/BitmapFactory$Options");
    jobject o = j.make(options, "()V");
    if (!o) return false;
    const jsize len = static_cast<jsize>(n);
    jbyteArray bytes = e->NewByteArray(len);
    if (!j.good() || !bytes) return false;
    e->SetByteArrayRegion(bytes, 0, len, reinterpret_cast<const jbyte*>(data));
    jmethodID open = e->GetStaticMethodID(factory, "decodeByteArray", "([BIILandroid/graphics/BitmapFactory$Options;)Landroid/graphics/Bitmap;");
    if (!j.good()) return false;
    const jfieldID bounds = e->GetFieldID(options, "inJustDecodeBounds", "Z"), sample = e->GetFieldID(options, "inSampleSize", "I"),
                   premul = e->GetFieldID(options, "inPremultiplied", "Z"), width = e->GetFieldID(options, "outWidth", "I"),
                   height = e->GetFieldID(options, "outHeight", "I"), space = e->GetFieldID(options, "inPreferredColorSpace", "Landroid/graphics/ColorSpace;");
    if (!j.good()) return false;
    e->SetBooleanField(o, bounds, JNI_TRUE);
    e->CallStaticObjectMethod(factory, open, bytes, 0, len, o);
    if (!j.good()) return false;
    const int64_t w = e->GetIntField(o, width), h = e->GetIntField(o, height);
    if (w < 1 || h < 1) return false;
    int k = 1;
    while (std::max(w, h) / k > kSide || (w / k) * (h / k) > kPixels) k *= 2;
    // as cores todas no mesmo espaço (o do ecrã), seja qual for a máquina que fotografou
    jclass named = j.cls("android/graphics/ColorSpace$Named"), spaces = j.cls("android/graphics/ColorSpace");
    if (j.ok) {
        const jfieldID f = e->GetStaticFieldID(named, "SRGB", "Landroid/graphics/ColorSpace$Named;");
        const jmethodID get = j.good() ? e->GetStaticMethodID(spaces, "get", "(Landroid/graphics/ColorSpace$Named;)Landroid/graphics/ColorSpace;") : nullptr;
        if (j.good()) { jobject s = e->CallStaticObjectMethod(spaces, get, e->GetStaticObjectField(named, f)); if (j.good()) e->SetObjectField(o, space, s); }
    }
    if (!j.ok) return false;
    e->SetBooleanField(o, bounds, JNI_FALSE);
    e->SetBooleanField(o, premul, JNI_FALSE);  // a cor inteira, com a transparência à parte
    e->SetIntField(o, sample, k);
    jobject bitmap = e->CallStaticObjectMethod(factory, open, bytes, 0, len, o);
    if (!j.good() || !bitmap) return false;  // também quando não há memória
    const bool ok = pixels(e, bitmap, &img->w, &img->h, &img->rgba);
    j.run(bitmap, "recycle", "()V");
    return ok;
}

class Gallery : public media::Source {
public:
    ~Gallery() override { stop(); }
    void start(ANativeActivity* activity) {
        activity_ = activity;
        java::machine() = activity->vm;
        photo::others() = &decode;
        quit_ = false;
        fd_ = java::mainLooper() ? eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC) : -1;
        if (fd_ >= 0 && ALooper_addFd(java::mainLooper(), fd_, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, &Gallery::called, this) != 1) { close(fd_); fd_ = -1; }
        worker_ = std::thread([this] { work(); });
    }
    /** Ao sair. O fio da interface está parado à espera desta: já não nos chama. */
    void stop() {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();
        if (fd_ >= 0) { ALooper_removeFd(java::mainLooper(), fd_); close(fd_); fd_ = -1; }
    }

    bool allowed() override {
        const int64_t t = now();
        if (allowed_ || (checked_ && t - checked_ < 300)) return allowed_;  // tirar a autorização fecha a app: não é preciso voltar a ver
        checked_ = t;
        JNIEnv* e = java::here();
        java::Frame frame(e, 8);
        if (!frame.ok) return false;
        java::Java j{e};
        const int r = j.num(activity_->clazz, "checkSelfPermission", "(Ljava/lang/String;)I", e->NewStringUTF(permission()));
        return allowed_ = j.ok && r == 0;
    }
    void ask() override { if (fd_ >= 0) { const uint64_t one = 1; (void)!write(fd_, &one, sizeof one); } }
    void refresh() override { { std::lock_guard<std::mutex> g(m_); stale_ = true; } wake_.notify_all(); }
    media::List list() override { std::lock_guard<std::mutex> g(m_); return list_; }
    std::shared_ptr<const media::Thumb> thumb(int64_t id) override {
        std::lock_guard<std::mutex> g(m_);
        Kept& k = thumbs_[id];
        k.used = ++clock_;
        if (!k.done && !k.asked) { k.asked = true; wanted_.push_back(id); wake_.notify_all(); }
        return k.thumb;
    }
    bool news() override { std::lock_guard<std::mutex> g(m_); const bool n = news_; news_ = false; return n; }
    bool read(int64_t id, std::vector<uint8_t>* file) override {
        static constexpr int64_t kMost = 256 << 20;
        JNIEnv* e = java::here();
        java::Frame frame(e, 16);
        if (!frame.ok) return false;
        java::Java j{e};
        jobject r = resolver(j), u = uri(j, id);
        jobject opened = j.get(r, "openFileDescriptor", "(Landroid/net/Uri;Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;", u, e->NewStringUTF("r"));
        const int fd = opened ? j.num(opened, "detachFd", "()I") : -1;
        if (!j.ok || fd < 0) return false;
        file->clear();
        struct stat st{};
        if (fstat(fd, &st) == 0 && st.st_size > 0 && st.st_size <= kMost) file->reserve(static_cast<size_t>(st.st_size));
        uint8_t part[65536];
        ssize_t n;
        while ((n = ::read(fd, part, sizeof part)) > 0 && static_cast<int64_t>(file->size()) <= kMost) file->insert(file->end(), part, part + n);
        close(fd);
        return n == 0 && !file->empty();
    }

private:
    static constexpr size_t kKept = 160, kWanted = 40;  // amostras guardadas; pedidos à espera
    static constexpr int kThumb = 160;                  // o lado mais curto de uma amostra
    struct Kept { std::shared_ptr<const media::Thumb> thumb; uint64_t used = 0; bool asked = false, done = false; };

    static int64_t now() { timespec t{}; clock_gettime(CLOCK_MONOTONIC, &t); return int64_t{t.tv_sec} * 1000 + t.tv_nsec / 1000000; }
    int sdk() const { return activity_->sdkVersion; }
    const char* permission() const { return sdk() >= 33 ? "android.permission.READ_MEDIA_IMAGES" : "android.permission.READ_EXTERNAL_STORAGE"; }
    jobject resolver(java::Java& j) { return j.get(activity_->clazz, "getContentResolver", "()Landroid/content/ContentResolver;"); }
    static jobject parse(java::Java& j, const std::string& text) {
        jclass c = j.cls("android/net/Uri");
        if (!c) return nullptr;
        jmethodID m = j.e->GetStaticMethodID(c, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
        if (!j.good()) return nullptr;
        jobject u = j.e->CallStaticObjectMethod(c, m, j.e->NewStringUTF(text.c_str()));
        return j.good() ? u : nullptr;
    }
    static jobject uri(java::Java& j, int64_t id) { return parse(j, "content://media/external/images/media/" + std::to_string(id)); }

    // ---------- fio da interface ----------

    static int called(int fd, int, void* data) {
        uint64_t n;
        (void)!::read(fd, &n, sizeof n);
        static_cast<Gallery*>(data)->request();
        return 1;
    }
    /** O pedido do Android. Quando ele já não o mostra (recusou-se de vez), abre a página da app nas definições. */
    void request() {
        JNIEnv* e = activity_->env;
        java::Frame frame(e, 24);
        if (!frame.ok) return;
        java::Java j{e};
        jstring name = e->NewStringUTF(permission());
        const bool again = j.yes(activity_->clazz, "shouldShowRequestPermissionRationale", "(Ljava/lang/String;)Z", name);
        if (asked_ && !again) {
            jstring package = static_cast<jstring>(j.get(activity_->clazz, "getPackageName", "()Ljava/lang/String;"));
            if (!package) return;
            const char* p = e->GetStringUTFChars(package, nullptr);
            jobject page = parse(j, std::string("package:") + (p ? p : ""));
            if (p) e->ReleaseStringUTFChars(package, p);
            jobject intent = j.make(j.cls("android/content/Intent"), "(Ljava/lang/String;Landroid/net/Uri;)V", e->NewStringUTF("android.settings.APPLICATION_DETAILS_SETTINGS"), page);
            if (intent) j.run(activity_->clazz, "startActivity", "(Landroid/content/Intent;)V", intent);
            return;
        }
        asked_ = true;
        jclass text = j.cls("java/lang/String");
        jobjectArray names = text ? e->NewObjectArray(1, text, name) : nullptr;
        if (j.good() && names) j.run(activity_->clazz, "requestPermissions", "([Ljava/lang/String;I)V", names, 1);
    }

    // ---------- fio da galeria ----------

    void work() {
        std::unique_lock<std::mutex> g(m_);
        while (!quit_) {
            if (stale_) {
                stale_ = false;
                g.unlock();
                auto l = std::make_shared<std::vector<media::Entry>>();
                const bool ok = query(l.get());
                g.lock();
                if (ok || !list_) { list_ = l; news_ = true; }
            } else if (!wanted_.empty()) {
                // o último a ser pedido é o que se está a ver; o que ficou muito para trás volta a pedir-se se for preciso
                const int64_t id = wanted_.back();
                wanted_.pop_back();
                while (wanted_.size() > kWanted) { thumbs_[wanted_.front()].asked = false; wanted_.erase(wanted_.begin()); }
                g.unlock();
                auto t = std::make_shared<media::Thumb>();
                make(id, t.get());
                g.lock();
                Kept& k = thumbs_[id];
                k.thumb = t; k.done = true; k.asked = false;
                news_ = true;
                forget();
            } else {
                wake_.wait(g);
            }
        }
    }
    void forget() {
        while (thumbs_.size() > kKept) {
            auto old = thumbs_.end();
            for (auto i = thumbs_.begin(); i != thumbs_.end(); ++i) if (!i->second.asked && (old == thumbs_.end() || i->second.used < old->second.used)) old = i;
            if (old == thumbs_.end()) return;
            thumbs_.erase(old);
        }
    }
    bool query(std::vector<media::Entry>* out) {
        JNIEnv* e = java::here();
        java::Frame frame(e, 32);
        if (!frame.ok) return false;
        java::Java j{e};
        jobject r = resolver(j), u = parse(j, "content://media/external/images/media");
        jclass text = j.cls("java/lang/String");
        if (!j.ok) return false;
        static constexpr const char* kColumns[3] = {"_id", "_display_name", "bucket_id"};
        jobjectArray columns = e->NewObjectArray(3, text, nullptr);
        if (!j.good()) return false;
        for (int i = 0; i < 3; ++i) e->SetObjectArrayElement(columns, i, e->NewStringUTF(kColumns[i]));
        jobject c = j.get(r, "query", "(Landroid/net/Uri;[Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;Ljava/lang/String;)Landroid/database/Cursor;",
                          u, columns, static_cast<jobject>(nullptr), static_cast<jobject>(nullptr), e->NewStringUTF("date_added DESC, _id DESC"));
        if (!c) return false;
        const jmethodID next = j.id(c, "moveToNext", "()Z"), number = j.id(c, "getLong", "(I)J"), word = j.id(c, "getString", "(I)Ljava/lang/String;");
        const auto string = [&](int i) {
            std::string s;
            jstring v = static_cast<jstring>(e->CallObjectMethod(c, word, i));
            if (!j.good() || !v) return s;
            if (const char* p = e->GetStringUTFChars(v, nullptr)) { s = p; e->ReleaseStringUTFChars(v, p); }
            e->DeleteLocalRef(v);
            return s;
        };
        while (j.ok) {
            const bool more = e->CallBooleanMethod(c, next);
            if (!j.good() || !more) break;
            media::Entry one;
            one.id = e->CallLongMethod(c, number, 0);
            if (!j.good()) break;
            one.name = string(1);
            one.folder = string(2);
            if (j.ok) out->push_back(std::move(one));
        }
        const bool ok = j.ok;
        j.ok = true;
        j.run(c, "close", "()V");
        return ok;
    }
    void make(int64_t id, media::Thumb* out) {
        JNIEnv* e = java::here();
        java::Frame frame(e, 16);
        if (!frame.ok) return;
        java::Java j{e};
        jobject r = resolver(j), bitmap = nullptr;
        if (sdk() >= 29) {
            jobject size = j.make(j.cls("android/util/Size"), "(II)V", kThumb * 2, kThumb * 2);
            jobject u = uri(j, id);
            bitmap = j.get(r, "loadThumbnail", "(Landroid/net/Uri;Landroid/util/Size;Landroid/os/CancellationSignal;)Landroid/graphics/Bitmap;", u, size, static_cast<jobject>(nullptr));
        } else if (jclass c = j.cls("android/provider/MediaStore$Images$Thumbnails")) {
            jmethodID m = e->GetStaticMethodID(c, "getThumbnail", "(Landroid/content/ContentResolver;JILandroid/graphics/BitmapFactory$Options;)Landroid/graphics/Bitmap;");
            if (j.good()) { bitmap = e->CallStaticObjectMethod(c, m, r, static_cast<jlong>(id), 1, static_cast<jobject>(nullptr)); if (!j.good()) bitmap = nullptr; }
        }
        media::Thumb whole;
        if (!pixels(e, bitmap, &whole.w, &whole.h, &whole.rgba)) return;
        j.run(bitmap, "recycle", "()V");
        // só o que faz falta para o quadradinho
        const int k = std::max(1, std::min(whole.w, whole.h) / kThumb);
        out->w = whole.w / k; out->h = whole.h / k;
        out->rgba.resize(static_cast<size_t>(out->w) * out->h * 4);
        for (int y = 0; y < out->h; ++y)
            for (int x = 0; x < out->w; ++x)
                for (int c = 0; c < 4; ++c) {
                    int sum = 0;
                    for (int b = 0; b < k; ++b) for (int a = 0; a < k; ++a) sum += whole.rgba[(static_cast<size_t>(y * k + b) * whole.w + x * k + a) * 4 + c];
                    out->rgba[(static_cast<size_t>(y) * out->w + x) * 4 + c] = static_cast<uint8_t>(sum / (k * k));
                }
    }

    ANativeActivity* activity_ = nullptr;
    int fd_ = -1;
    bool allowed_ = false, asked_ = false;
    int64_t checked_ = 0;
    std::thread worker_;
    std::mutex m_;
    std::condition_variable wake_;
    bool quit_ = false, stale_ = false, news_ = false;
    media::List list_;
    std::map<int64_t, Kept> thumbs_;
    std::vector<int64_t> wanted_;
    uint64_t clock_ = 0;
};

}  // namespace studio::gallery
