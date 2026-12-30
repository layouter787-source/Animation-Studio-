// As imagens e os vídeos do telemóvel, por JNI. Escolhe-se na galeria do próprio Android, que abre por cima da app (desde o Android 13).
// Uma NativeActivity não recebe a resposta dela, mas o Android dá à app acesso a cada coisa escolhida: quando a galeria fecha pergunta-se a que é que se
// tem acesso, e é isso que se escolheu ([look]). Um som escolhe-se da mesma maneira, nos ficheiros do telemóvel ([heard]). Antes disso, há a lista (MediaStore) num painel nosso. Tudo num fio à parte; só os pedidos ao Android
// correm no fio da interface.
// Também abre os formatos que não são PNG (JPEG, WebP, HEIC), com o descodificador do telemóvel.
#pragma once
#include <android/bitmap.h>
#include <android/native_activity.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "studio_lang.hpp"
#include "studio_java.hpp"
#include "studio_media.hpp"
#include "studio_space.hpp"
#include "studio_video.hpp"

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

inline jobject parse(java::Java& j, const std::string& text) {
    jclass c = j.cls("android/net/Uri");
    if (!c) return nullptr;
    jmethodID m = j.e->GetStaticMethodID(c, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
    if (!j.good()) return nullptr;
    jobject u = j.e->CallStaticObjectMethod(c, m, j.e->NewStringUTF(text.c_str()));
    return j.good() ? u : nullptr;
}
inline std::string textOf(java::Java& j, jobject from) {
    std::string s;
    jstring v = static_cast<jstring>(from);
    if (!v || !j.ok) return s;
    if (const char* p = j.e->GetStringUTFChars(v, nullptr)) { s = p; j.e->ReleaseStringUTFChars(v, p); }
    return s;
}
/** Copia tudo o que falta de um ficheiro aberto para outro. */
inline bool pour(int in, int out) {
    std::vector<uint8_t> part(1 << 18);
    ssize_t n;
    while ((n = ::read(in, part.data(), part.size())) != 0) {
        if (n < 0) return false;
        for (ssize_t at = 0; at < n;) { const ssize_t w = ::write(out, part.data() + at, static_cast<size_t>(n - at)); if (w <= 0) return false; at += w; }
    }
    return true;
}
/** Um ficheiro de outra app (ou nosso, na galeria), aberto para ler ou escrever; -1 = não deixam. */
inline int descriptor(java::Java& j, jobject activity, jobject uri, const char* how = "r") {
    jobject r = j.get(activity, "getContentResolver", "()Landroid/content/ContentResolver;");
    jobject opened = uri ? j.get(r, "openFileDescriptor", "(Landroid/net/Uri;Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;", uri, j.e->NewStringUTF(how)) : nullptr;
    const int fd = opened ? j.num(opened, "detachFd", "()I") : -1;
    return j.ok ? fd : -1;
}

/**
 * O que outras apps mandam para esta ("Partilhar" ou "Abrir com"). Quem recebe é uma janela só para isso (Receber, no manifesto): copia o
 * ficheiro, chama a app e fecha-se. A app nunca corre em duas janelas, que mexeriam no mesmo projeto.
 */
struct Parcel { std::string path, name; };
class Inbox {
public:
    static Inbox& get() { static Inbox b; return b; }
    void put(Parcel p) { std::lock_guard<std::mutex> g(m_); all_.push_back(std::move(p)); }
    bool take(Parcel* p) {
        std::lock_guard<std::mutex> g(m_);
        if (all_.empty()) return false;
        *p = std::move(all_.front());
        all_.pop_front();
        return true;
    }
private:
    std::mutex m_;
    std::deque<Parcel> all_;
};
/** Abre o que chegou: um cenário 3D, um ZIP, ou então um vídeo. */
inline std::shared_ptr<media::Reel> open(const Parcel& p) {
    if (auto s = media::Space::open(p.path, p.name)) { std::remove(p.path.c_str()); return s; }
    uint8_t head[4] = {0, 0, 0, 0};
    const int fd = ::open(p.path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return nullptr;
    const bool zip = ::read(fd, head, 4) == 4 && head[0] == 'P' && head[1] == 'K';
    std::shared_ptr<media::Reel> r;
    if (zip) { close(fd); r = media::ZipReel::open(p.path, p.name); }
    else r = video::Reel::open(fd, p.name);
    if (!zip && !r && ear::hears(p.path)) return std::make_shared<media::Tune>(p.path, p.name);  // só som: o ficheiro apaga-se quando acabar
    if (!zip || !r) std::remove(p.path.c_str());  // o vídeo continua aberto; o ZIP apaga-se quando acabar
    return r;
}

/** O nome que a pessoa conhece de um ficheiro de outra app, sem a extensão. */
inline std::string nameOf(java::Java& j, jobject activity, jobject uri) {
    std::string s;
    jobject r = j.get(activity, "getContentResolver", "()Landroid/content/ContentResolver;");
    jclass string = j.cls("java/lang/String");
    jobjectArray columns = string ? j.e->NewObjectArray(1, string, j.e->NewStringUTF("_display_name")) : nullptr;
    jobject c = j.get(r, "query", "(Landroid/net/Uri;[Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;Ljava/lang/String;)Landroid/database/Cursor;",
                      uri, columns, static_cast<jobject>(nullptr), static_cast<jobject>(nullptr), static_cast<jobject>(nullptr));
    if (c) {
        if (j.yes(c, "moveToFirst", "()Z")) s = textOf(j, static_cast<jstring>(j.get(c, "getString", "(I)Ljava/lang/String;", 0)));
        j.ok = true;
        j.run(c, "close", "()V");
    }
    j.ok = true;
    const size_t dot = s.rfind('.');
    if (dot != std::string::npos && dot > 0) s.resize(dot);
    return s.empty() ? tr("Importado") : s;
}
/** O Java escreve os sinais fora do plano básico (emojis) em duas metades: volta a juntá-las, como estão no disco. */
inline std::string joined(const std::string& s) {
    std::string out;
    const auto u = [&](size_t i) { return static_cast<uint32_t>(static_cast<unsigned char>(s[i])); };
    for (size_t i = 0; i < s.size(); ++i) {
        if (i + 5 < s.size() && u(i) == 0xED && (u(i + 1) & 0xF0) == 0xA0 && u(i + 3) == 0xED && (u(i + 4) & 0xF0) == 0xB0) {
            const uint32_t c = 0x10000 + (((u(i + 1) & 0x0F) << 6 | (u(i + 2) & 0x3F)) << 10 | ((u(i + 4) & 0x0F) << 6 | (u(i + 5) & 0x3F)));
            for (const uint32_t b : {0xF0 | c >> 18, 0x80 | (c >> 12 & 0x3F), 0x80 | (c >> 6 & 0x3F), 0x80 | (c & 0x3F)}) out += static_cast<char>(b);
            i += 5;
        } else out += s[i];
    }
    return out;
}

/** Copia o que veio no pedido que abriu esta janela e chama a app. */
class Receiver {
public:
    /** Esta janela é a de receber? */
    static bool is(ANativeActivity* a) {
        java::machine() = a->vm;
        JNIEnv* e = java::here();
        java::Frame frame(e, 16);
        if (!frame.ok) return false;
        java::Java j{e};
        jobject intent = j.get(a->clazz, "getIntent", "()Landroid/content/Intent;");
        const std::string what = textOf(j, static_cast<jstring>(intent ? j.get(intent, "getAction", "()Ljava/lang/String;") : nullptr));
        return what == "android.intent.action.VIEW" || what == "android.intent.action.SEND";
    }
    /** Corre num fio à parte: um ficheiro grande leva tempo a copiar. */
    static void work(ANativeActivity* a) {
        JNIEnv* e = java::here();
        java::Frame frame(e, 48);
        if (!frame.ok) return;
        java::Java j{e};
        jobject intent = j.get(a->clazz, "getIntent", "()Landroid/content/Intent;");
        jobject uri = intent ? j.get(intent, "getData", "()Landroid/net/Uri;") : nullptr;
        if (!uri && j.ok) uri = j.get(intent, "getParcelableExtra", "(Ljava/lang/String;)Landroid/os/Parcelable;", e->NewStringUTF("android.intent.extra.STREAM"));
        const int in = uri ? descriptor(j, a->clazz, uri) : -1;
        if (in >= 0) {
            Parcel p;
            const std::string folder = std::string(a->internalDataPath) + "/recebidos";
            mkdir(folder.c_str(), 0700);
            timespec t{};
            clock_gettime(CLOCK_REALTIME, &t);
            p.path = folder + "/" + std::to_string(static_cast<long long>(t.tv_sec)) + "-" + std::to_string(t.tv_nsec);
            p.name = nameOf(j, a->clazz, uri);
            if (copy(in, p.path)) Inbox::get().put(std::move(p)); else std::remove(p.path.c_str());
            close(in);
        }
        j.ok = true;
        jobject package = j.get(a->clazz, "getPackageName", "()Ljava/lang/String;");
        jobject manager = j.get(a->clazz, "getPackageManager", "()Landroid/content/pm/PackageManager;");
        jobject app = j.get(manager, "getLaunchIntentForPackage", "(Ljava/lang/String;)Landroid/content/Intent;", package);
        if (app) j.run(a->clazz, "startActivity", "(Landroid/content/Intent;)V", app);  // traz para a frente a que já estiver aberta
        ANativeActivity_finish(a);
    }
    /** Ao abrir a app: o que ficou de uma vez que não acabou (de antes deste processo; o que já chegou a este ainda se vai abrir). */
    static void tidy(const std::string& root, const std::vector<std::string>& keep) {
        const std::string folder = root + "/recebidos";
        DIR* d = opendir(folder.c_str());
        if (!d) return;
        while (const dirent* f = readdir(d)) {
            const std::string path = folder + "/" + f->d_name;
            struct stat st{};
            if (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_mtime < born && std::find(keep.begin(), keep.end(), path) == keep.end()) std::remove(path.c_str());
        }
        closedir(d);
    }

private:
    inline static const time_t born = time(nullptr);
    static bool copy(int in, const std::string& path) {
        const int out = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (out < 0) return false;
        const bool ok = pour(in, out);
        return close(out) == 0 && ok;
    }
};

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
        bool all = true;
        for (const char* p : permissions()) all = all && j.num(activity_->clazz, "checkSelfPermission", "(Ljava/lang/String;)I", e->NewStringUTF(p)) == 0;
        return allowed_ = j.ok && all;
    }
    void browse() override { browse_ = true; ask(); }
    std::shared_ptr<media::Reel> video(const media::Entry& one) override {
        JNIEnv* e = java::here();
        java::Frame frame(e, 16);
        if (!frame.ok) return nullptr;
        java::Java j{e};
        const size_t dot = one.name.rfind('.');
        return video::Reel::open(descriptor(j, activity_->clazz, uri(j, one.id, true)), dot == std::string::npos ? one.name : one.name.substr(0, dot));
    }
    bool fetch(const media::Entry& one, const std::string& path, int64_t room, std::atomic<int>* part, const std::atomic<bool>& quit) override {
        JNIEnv* e = java::here();
        java::Frame frame(e, 16);
        if (!frame.ok) return false;
        java::Java j{e};
        const int in = descriptor(j, activity_->clazz, uri(j, one.id, true));
        if (in < 0) return false;
        struct stat st{};
        const int64_t size = fstat(in, &st) == 0 ? static_cast<int64_t>(st.st_size) : 0;
        const int out = room >= 0 && size > room ? -1 : ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        bool ok = out >= 0;
        std::vector<uint8_t> some(1 << 18);
        for (int64_t done = 0; ok;) {
            const ssize_t n = ::read(in, some.data(), some.size());
            if (n == 0) { ok = done > 0; break; }
            ok = n > 0 && !quit;
            for (ssize_t at = 0; ok && at < n;) { const ssize_t w = ::write(out, some.data() + at, static_cast<size_t>(n - at)); ok = w > 0; at += w; }
            done += n;
            if (size > 0) *part = static_cast<int>(std::min<int64_t>(1000, done * 1000 / size));
        }
        close(in);
        if (out >= 0 && close(out) != 0) ok = false;
        if (!ok && out >= 0) std::remove(path.c_str());
        return ok;
    }
    bool pick(bool image) override {
        return pickAs(image ? kImage : kAny);
    }
    bool pickStills() override { return pickAs(kImages); }
    bool pickAs(int what) {
        if (sdk() < 33 || broken_ || fd_ < 0) return false;
        { std::lock_guard<std::mutex> g(m_); picks_.clear(); choice_ = Choice::Waiting; }
        pick_ = what;
        ask();
        return true;
    }
    bool pickSound() override {
        if (deaf_ || fd_ < 0) return false;
        { std::lock_guard<std::mutex> g(m_); picks_.clear(); choice_ = Choice::Waiting; }
        pick_ = kSound;
        ask();
        return true;
    }
    Choice picked(std::vector<media::Entry>* out) override {
        std::lock_guard<std::mutex> g(m_);
        if (choice_ == Choice::Made) out->swap(picks_);
        return choice_;
    }
    /** A app foi para trás de outra janela, ou voltou. Só conta a volta depois de a galeria ter aparecido. */
    void covered() { int is = 1; out_.compare_exchange_strong(is, 2); }
    void uncovered() {
        int is = 2;
        if (!out_.compare_exchange_strong(is, 0)) return;
        { std::lock_guard<std::mutex> g(m_); look_ = true; }
        wake_.notify_all();
    }
    // ---------- sons ----------
    bool soundsAllowed() override {
        const int64_t t = now();
        if (heard_ || (heardAt_ && t - heardAt_ < 300)) return heard_;
        heardAt_ = t;
        JNIEnv* e = java::here();
        java::Frame frame(e, 8);
        if (!frame.ok) return false;
        java::Java j{e};
        return heard_ = j.num(activity_->clazz, "checkSelfPermission", "(Ljava/lang/String;)I", e->NewStringUTF(permissions(Sounds)[0])) == 0 && j.ok;
    }
    void askSounds() override { asking_ = Sounds; ask(); }
    bool voiceAllowed() override {
        const int64_t t = now();
        if (voice_ || (voiceAt_ && t - voiceAt_ < 300)) return voice_;
        voiceAt_ = t;
        JNIEnv* e = java::here();
        java::Frame frame(e, 8);
        if (!frame.ok) return false;
        java::Java j{e};
        return voice_ = j.num(activity_->clazz, "checkSelfPermission", "(Ljava/lang/String;)I", e->NewStringUTF(permissions(Voice)[0])) == 0 && j.ok;
    }
    void askVoice() override { asking_ = Voice; ask(); }
    void refreshSounds() override { { std::lock_guard<std::mutex> g(m_); sounds_ = nullptr; listen_ = true; } wake_.notify_all(); }
    media::List sounds() override { std::lock_guard<std::mutex> g(m_); return sounds_; }
    bool readSound(int64_t id, std::vector<uint8_t>* file) override { return pull(id < 0 ? downloaded(-id) : "content://media/external/audio/media/" + std::to_string(id), media::Tune::kMost, file); }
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
    bool read(int64_t id, std::vector<uint8_t>* file) override { return pull(address(id), 256 << 20, file); }

private:
    /** O ficheiro inteiro, tal como é. */
    bool pull(const std::string& from, int64_t kMost, std::vector<uint8_t>* file) {
        JNIEnv* e = java::here();
        java::Frame frame(e, 16);
        if (!frame.ok) return false;
        java::Java j{e};
        const int fd = descriptor(j, activity_->clazz, parse(j, from));
        if (fd < 0) return false;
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
    static constexpr int64_t kDownloads = 4000;
    static constexpr int kThumb = 160;                  // o lado mais curto de uma amostra
    struct Kept { std::shared_ptr<const media::Thumb> thumb; uint64_t used = 0; bool asked = false, done = false; };

    static int64_t now() { timespec t{}; clock_gettime(CLOCK_MONOTONIC, &t); return int64_t{t.tv_sec} * 1000 + t.tv_nsec / 1000000; }
    int sdk() const { return activity_->sdkVersion; }
    enum Need : int { Pictures, Sounds, Voice };
    std::vector<const char*> permissions(int need = Pictures) const {
        if (need == Voice) return {"android.permission.RECORD_AUDIO"};
        if (need == Sounds && sdk() >= 33) return {"android.permission.READ_MEDIA_AUDIO"};
        if (sdk() >= 33) return {"android.permission.READ_MEDIA_IMAGES", "android.permission.READ_MEDIA_VIDEO"};
        if (sdk() >= 29) return {"android.permission.READ_EXTERNAL_STORAGE"};
        return {"android.permission.READ_EXTERNAL_STORAGE", "android.permission.WRITE_EXTERNAL_STORAGE"};
    }
    jobject resolver(java::Java& j) { return j.get(activity_->clazz, "getContentResolver", "()Landroid/content/ContentResolver;"); }
    static std::string address(int64_t id, bool film = false) { return std::string("content://media/external/") + (film ? "video" : "images") + "/media/" + std::to_string(id); }
    static jobject uri(java::Java& j, int64_t id, bool film = false) { return parse(j, address(id, film)); }
    /** Uma transferência feita pelo próprio Android: só se conhece pelo número dela. */
    static std::string downloaded(int64_t id) { return "content://com.android.providers.downloads.documents/document/" + std::to_string(id); }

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
        if (browse_.exchange(false)) { files(j); return; }
        if (const int what = pick_.exchange(0)) { launch(j, what); return; }
        const int need = asking_.exchange(Pictures);
        bool& asked = asked_[need];
        bool again = false;
        for (const char* p : permissions(need)) again = again || j.yes(activity_->clazz, "shouldShowRequestPermissionRationale", "(Ljava/lang/String;)Z", e->NewStringUTF(p));
        if (asked && !again) {
            jstring package = static_cast<jstring>(j.get(activity_->clazz, "getPackageName", "()Ljava/lang/String;"));
            if (!package) return;
            const char* p = e->GetStringUTFChars(package, nullptr);
            jobject page = parse(j, std::string("package:") + (p ? p : ""));
            if (p) e->ReleaseStringUTFChars(package, p);
            jobject intent = j.make(j.cls("android/content/Intent"), "(Ljava/lang/String;Landroid/net/Uri;)V", e->NewStringUTF("android.settings.APPLICATION_DETAILS_SETTINGS"), page);
            if (intent) j.run(activity_->clazz, "startActivity", "(Landroid/content/Intent;)V", intent);
            return;
        }
        asked = true;
        jclass text = j.cls("java/lang/String");
        const std::vector<const char*> all = permissions(need);
        jobjectArray names = text ? e->NewObjectArray(static_cast<jsize>(all.size()), text, nullptr) : nullptr;
        for (size_t i = 0; names && i < all.size(); ++i) e->SetObjectArrayElement(names, static_cast<jsize>(i), e->NewStringUTF(all[i]));
        if (j.good() && names) j.run(activity_->clazz, "requestPermissions", "([Ljava/lang/String;I)V", names, 1);
    }

    /** Os ficheiros transferidos, na app de ficheiros do telemóvel. */
    void files(java::Java& j) {
        jobject intent = j.make(j.cls("android/content/Intent"), "(Ljava/lang/String;)V", j.e->NewStringUTF("android.intent.action.VIEW_DOWNLOADS"));
        if (intent) j.run(activity_->clazz, "startActivity", "(Landroid/content/Intent;)V", intent);
    }

    // A galeria do Android. O que ela dá a quem a chamou são endereços kPicked + número, com acesso de leitura que se pode guardar; esse
    // sinal ("pode-se guardar") tira-se antes de a abrir, por isso no fim só o têm as coisas escolhidas desta vez.
    static constexpr int kRead = 1, kKeep = 0x40;
    enum : int { kAny = 1, kImage, kSound, kImages };  // o que se quer escolher
    static std::string pickedFolder() { return "content://media/picker/" + std::to_string(getuid() / 100000) + "/com.android.providers.media.photopicker/media"; }

    void launch(java::Java& j, int what) {
        JNIEnv* e = j.e;
        jobject package = j.get(activity_->clazz, "getPackageName", "()Ljava/lang/String;");
        const bool sound = what == kSound;
        std::vector<std::string> old{pickedFolder()};
        if (sound) { old.clear(); for (const char* who : {"providers.media", "providers.downloads", "externalstorage"}) old.push_back(std::string("content://com.android.") + who + ".documents/document"); }
        for (const std::string& o : old) {
            j.run(activity_->clazz, "revokeUriPermission", "(Ljava/lang/String;Landroid/net/Uri;I)V", package, parse(j, o), kRead);
            j.ok = true;
        }
        jobject intent = j.make(j.cls("android/content/Intent"), "(Ljava/lang/String;)V", e->NewStringUTF(sound ? "android.intent.action.OPEN_DOCUMENT" : "android.provider.action.PICK_IMAGES"));
        if (sound) {
            j.get(intent, "addCategory", "(Ljava/lang/String;)Landroid/content/Intent;", e->NewStringUTF("android.intent.category.OPENABLE"));
            j.get(intent, "setType", "(Ljava/lang/String;)Landroid/content/Intent;", e->NewStringUTF("audio/*"));
        } else if (what == kImage || what == kImages) j.get(intent, "setType", "(Ljava/lang/String;)Landroid/content/Intent;", e->NewStringUTF("image/*"));
        if (!sound && what != kImage) j.get(intent, "putExtra", "(Ljava/lang/String;I)Landroid/content/Intent;", e->NewStringUTF("android.provider.extra.PICK_IMAGES_MAX"), 100);
        j.get(intent, "putExtra", "(Ljava/lang/String;Z)Landroid/content/Intent;", e->NewStringUTF("android.intent.extra.LOCAL_ONLY"), static_cast<jboolean>(JNI_TRUE));  // o que está só na nuvem não se saberia qual é
        seeking_ = sound;
        out_ = 1;
        if (j.ok) j.run(activity_->clazz, "startActivityForResult", "(Landroid/content/Intent;I)V", intent, 2);
        if (j.ok) return;
        out_ = 0;
        (sound ? deaf_ : broken_) = true;
        std::lock_guard<std::mutex> g(m_);
        choice_ = Choice::Broken;
    }

    // ---------- fio da galeria ----------

    /** O que se escolheu, de entre [all]. */
    std::vector<media::Entry> look(const std::vector<media::Entry>& all) {
        std::vector<std::string> where;
        for (const media::Entry& e : all) where.push_back(pickedFolder() + "/" + std::to_string(e.id));
        std::vector<media::Entry> got;
        for (const size_t i : granted(where)) got.push_back(all[i]);
        return got;
    }
    /** O som que se escolheu nos ficheiros do telemóvel. */
    std::vector<media::Entry> heard() {
        std::vector<media::Entry> all;
        std::vector<std::string> paths, where;
        std::vector<size_t> whose;
        query("audio", true, &all, &paths);
        for (size_t i = 0; i < all.size(); ++i) for (std::string& a : media::addresses(all[i].id, joined(paths[i]))) { where.push_back(std::move(a)); whose.push_back(i); }
        if (const std::vector<size_t> yes = granted(where); !yes.empty()) return {all[whose[yes[0]]]};
        where.clear();
        for (int64_t n = 1; n <= kDownloads; ++n) where.push_back(downloaded(n));
        const std::vector<size_t> yes = granted(where);
        if (yes.empty()) return {};
        media::Entry one;
        one.id = -static_cast<int64_t>(yes[0] + 1);
        one.ms = 0;
        JNIEnv* e = java::here();
        java::Frame frame(e, 24);
        if (!frame.ok) return {};
        java::Java j{e};
        one.name = nameOf(j, activity_->clazz, parse(j, where[yes[0]]));
        return {one};
    }
    /** A quais destes endereços a app tem acesso que se possa guardar (os índices deles). */
    std::vector<size_t> granted(const std::vector<std::string>& all) {
        const size_t kPart = sdk() >= 31 ? 400 : 1;  // cabem num só pedido ao Android; antes do 12 pergunta-se por cada um
        std::vector<size_t> got;
        for (size_t at = 0; at < all.size(); at += kPart) {
            const size_t n = std::min(kPart, all.size() - at);
            JNIEnv* e = java::here();
            java::Frame frame(e, 32);
            if (!frame.ok) return got;
            java::Java j{e};
            if (kPart == 1) {
                const int is = j.num(activity_->clazz, "checkUriPermission", "(Landroid/net/Uri;III)I", parse(j, all[at]), static_cast<jint>(getpid()), static_cast<jint>(getuid()), static_cast<jint>(kRead | kKeep));
                if (j.ok && is == 0) got.push_back(at);
                continue;
            }
            jobject list = j.make(j.cls("java/util/ArrayList"), "(I)V", static_cast<jint>(n));
            const jmethodID add = j.id(list, "add", "(Ljava/lang/Object;)Z");
            for (size_t i = 0; j.ok && i < n; ++i) {
                java::Frame one(e, 8);
                if (jobject u = parse(j, all[at + i])) e->CallBooleanMethod(list, add, u);
                j.good();
            }
            jintArray is = static_cast<jintArray>(j.get(activity_->clazz, "checkUriPermissions", "(Ljava/util/List;III)[I", list, static_cast<jint>(getpid()), static_cast<jint>(getuid()), static_cast<jint>(kRead | kKeep)));
            if (!is || e->GetArrayLength(is) != static_cast<jsize>(n)) return got;
            std::vector<jint> yes(n);
            e->GetIntArrayRegion(is, 0, static_cast<jsize>(n), yes.data());
            for (size_t i = 0; i < n; ++i) if (yes[i] == 0) got.push_back(at + i);
        }
        return got;
    }

    void work() {
        std::unique_lock<std::mutex> g(m_);
        while (!quit_) {
            if (look_ && seeking_) {
                look_ = false;
                g.unlock();
                std::vector<media::Entry> one = heard();
                g.lock();
                picks_.swap(one);
                choice_ = Choice::Made;
            } else if (stale_ || look_) {
                const bool looking = std::exchange(look_, false);  // a lista lê-se outra vez: a imagem pode ter acabado de chegar
                stale_ = false;
                g.unlock();
                auto l = std::make_shared<std::vector<media::Entry>>();
                const bool ok = query("images", false, l.get());
                if (std::vector<media::Entry> films; query("video", true, &films)) l->insert(l->end(), films.begin(), films.end());
                std::stable_sort(l->begin(), l->end(), [](const media::Entry& a, const media::Entry& b) { return a.date > b.date; });
                std::vector<media::Entry> picks;
                if (looking) picks = look(*l);
                std::set<int64_t> films;
                for (const media::Entry& e : *l) if (e.ms >= 0) films.insert(e.id);
                g.lock();
                films_.swap(films);
                if (looking) { picks_.swap(picks); choice_ = Choice::Made; }
                if (ok || !list_) { list_ = l; news_ = true; }
            } else if (listen_) {
                listen_ = false;
                g.unlock();
                auto l = std::make_shared<std::vector<media::Entry>>();
                query("audio", true, l.get());
                g.lock();
                if (!listen_) sounds_ = l;
            } else if (!wanted_.empty()) {
                // o último a ser pedido é o que se está a ver; o que ficou muito para trás volta a pedir-se se for preciso
                const int64_t id = wanted_.back();
                wanted_.pop_back();
                while (wanted_.size() > kWanted) { thumbs_[wanted_.front()].asked = false; wanted_.erase(wanted_.begin()); }
                const bool film = films_.count(id) != 0;
                g.unlock();
                auto t = std::make_shared<media::Thumb>();
                make(id, film, t.get());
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
    /** [timed]: também quanto dura; [paths]: e onde está cada um. */
    bool query(const char* kind, bool timed, std::vector<media::Entry>* out, std::vector<std::string>* paths = nullptr) {
        JNIEnv* e = java::here();
        java::Frame frame(e, 32);
        if (!frame.ok) return false;
        java::Java j{e};
        jobject r = resolver(j), u = parse(j, std::string("content://media/external/") + kind + "/media");
        jclass text = j.cls("java/lang/String");
        if (!j.ok) return false;
        const char* const names[5] = {"_id", "_display_name", "date_added", "duration", "_data"};
        const int count = paths ? 5 : timed ? 4 : 3;
        jobjectArray columns = e->NewObjectArray(count, text, nullptr);
        if (!j.good()) return false;
        for (int i = 0; i < count; ++i) e->SetObjectArrayElement(columns, i, e->NewStringUTF(names[i]));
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
            one.date = e->CallLongMethod(c, number, 2);
            if (j.good() && timed) { one.ms = std::max<int64_t>(0, e->CallLongMethod(c, number, 3)); j.good(); }
            if (!j.ok) break;
            out->push_back(std::move(one));
            if (paths) paths->push_back(string(4));
        }
        const bool ok = j.ok;
        j.ok = true;
        j.run(c, "close", "()V");
        return ok;
    }
    void make(int64_t id, bool film, media::Thumb* out) {
        JNIEnv* e = java::here();
        java::Frame frame(e, 16);
        if (!frame.ok) return;
        java::Java j{e};
        jobject r = resolver(j), bitmap = nullptr;
        if (sdk() >= 29) {
            jobject size = j.make(j.cls("android/util/Size"), "(II)V", kThumb * 2, kThumb * 2);
            jobject u = uri(j, id, film);
            bitmap = j.get(r, "loadThumbnail", "(Landroid/net/Uri;Landroid/util/Size;Landroid/os/CancellationSignal;)Landroid/graphics/Bitmap;", u, size, static_cast<jobject>(nullptr));
        } else if (jclass c = j.cls(film ? "android/provider/MediaStore$Video$Thumbnails" : "android/provider/MediaStore$Images$Thumbnails")) {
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
    std::atomic<bool> browse_{false}, broken_{false}, deaf_{false};  // [broken_]: não há galeria; [deaf_]: não há ficheiros para escolher sons
    std::atomic<bool> seeking_{false};              // o que está aberto por cima da app é para escolher um som
    std::atomic<int> pick_{0};  // abrir a galeria: o que se quer escolher
    std::atomic<int> out_{0};   // a galeria: 1 = pedida, 2 = por cima da app
    std::atomic<int> asking_{Pictures};  // para que é o pedido
    bool allowed_ = false, heard_ = false, voice_ = false, asked_[3] = {};
    int64_t checked_ = 0, heardAt_ = 0, voiceAt_ = 0;
    media::List sounds_;
    bool listen_ = false;
    std::thread worker_;
    std::mutex m_;
    std::condition_variable wake_;
    bool quit_ = false, stale_ = false, news_ = false, look_ = false;
    Choice choice_ = Choice::Broken;
    std::vector<media::Entry> picks_;
    media::List list_;
    std::set<int64_t> films_;  // quais são vídeos
    std::map<int64_t, Kept> thumbs_;
    std::vector<int64_t> wanted_;
    uint64_t clock_ = 0;
};

}  // namespace studio::gallery
