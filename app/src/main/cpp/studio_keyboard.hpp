// O teclado do telemóvel, o que a pessoa tem instalado (com os acentos, o corretor e a voz dela). Uma NativeActivity só recebe teclas
// soltas, sem acentos; por isso cria-se um campo de texto do sistema, com um píxel, que recebe o que se escreve, e a app lê-o e desenha
// o seu. Tudo em C++, por JNI. O Android só deixa mexer nos campos no fio da interface: o trabalho corre lá, chamado pelo Looper dele.
#pragma once
#include <android/looper.h>
#include <android/native_activity.h>
#include <jni.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <cstdint>
#include <mutex>
#include <string>

#include "studio_typing.hpp"

namespace studio::keyboard {

class Keyboard {
public:
    /** No fio da interface, ao arrancar (studio_onCreate). */
    static void atStart() { mainLooper() = ALooper_forThread(); }

    void start(ANativeActivity* activity, ALooper* app) {
        ALooper* looper = mainLooper();
        if (!looper) return;
        activity_ = activity;
        app_ = app;
        fd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (fd_ >= 0 && ALooper_addFd(looper, fd_, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, &Keyboard::called, this) == 1) return;
        if (fd_ >= 0) close(fd_);
        fd_ = -1;
    }
    /** Ao sair. O fio da interface está parado à espera desta: já não nos chama. */
    void stop() {
        if (fd_ < 0) return;
        ALooper_removeFd(mainLooper(), fd_);
        std::lock_guard<std::mutex> g(m_);
        close(fd_);
        fd_ = -1;
        if (!view_) return;
        JNIEnv* env = nullptr;
        if (activity_->vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
            env->DeleteGlobalRef(view_);
            activity_->vm->DetachCurrentThread();
        }
        view_ = nullptr;
    }

    struct News {
        bool text = false, done = false;  // há texto novo; acabou-se de escrever
        std::string value;
        size_t caret = 0;
        bool all = false;
        float height = 0;  // quanto do ecrã tapa (0 = não se sabe)
    };
    /** Uma vez por volta, no fio da app. [f]: o campo onde se escreve, ou nulo (o teclado fecha-se). */
    News sync(const typing::Field* f, int64_t tMs) {
        News n;
        if (fd_ < 0) return n;
        std::lock_guard<std::mutex> g(m_);
        if (!f && !on_) return n;
        if (!f) { on_ = false; ++order_; ring(); return n; }
        if (!on_ || f != field_ || f->serial != serial_) {
            const bool same = on_ && f == field_;
            on_ = true;
            field_ = f;
            serial_ = f->serial;
            ask_ = *f;
            ++order_;
            fresh_ = done_ = false;
            if (!same) { seen_ = false; gone_ = 0; }
            ring();
            asked_ = tMs;
            return n;
        }
        if (tMs - asked_ >= 30) { asked_ = tMs; ring(); }  // ler o campo
        n.height = height_;
        if (served_ != order_) return n;
        if (height_ > 0) { seen_ = true; gone_ = 0; }
        else if (seen_ && !gone_) gone_ = tMs;
        n.done = done_ || (gone_ && tMs - gone_ > 300);  // a tecla de terminar, ou a pessoa baixou o teclado
        n.text = fresh_;
        n.value = value_;
        n.caret = caret_;
        n.all = all_;
        fresh_ = done_ = false;
        return n;
    }

private:
    static ALooper*& mainLooper() { static ALooper* l = nullptr; return l; }
    void ring() { const uint64_t one = 1; (void)!write(fd_, &one, sizeof one); }
    static int called(int fd, int, void* data) {
        uint64_t n;
        (void)!read(fd, &n, sizeof n);
        static_cast<Keyboard*>(data)->serve();
        return 1;
    }

    // ---------- fio da interface ----------

    /** Chamadas ao Java sem deixar exceções a meio: depois de uma, as seguintes não fazem nada. */
    struct Java {
        JNIEnv* e;
        bool ok = true;
        bool good() { if (e->ExceptionCheck()) { e->ExceptionClear(); ok = false; } return ok; }
        jclass cls(const char* name) { if (!ok) return nullptr; jclass c = e->FindClass(name); return good() ? c : nullptr; }
        jmethodID id(jobject o, const char* name, const char* sig) {
            if (!ok || !o) { ok = false; return nullptr; }
            jclass c = e->GetObjectClass(o);
            jmethodID m = e->GetMethodID(c, name, sig);
            e->DeleteLocalRef(c);
            return good() ? m : nullptr;
        }
        template <class... A> void run(jobject o, const char* name, const char* sig, A... a) { if (jmethodID m = id(o, name, sig)) { e->CallVoidMethod(o, m, a...); good(); } }
        template <class... A> jobject get(jobject o, const char* name, const char* sig, A... a) {
            jmethodID m = id(o, name, sig);
            if (!m) return nullptr;
            jobject r = e->CallObjectMethod(o, m, a...);
            return good() ? r : nullptr;
        }
        template <class... A> int num(jobject o, const char* name, const char* sig, A... a) { jmethodID m = id(o, name, sig); if (!m) return 0; const jint r = e->CallIntMethod(o, m, a...); return good() ? r : 0; }
        template <class... A> bool yes(jobject o, const char* name, const char* sig, A... a) { jmethodID m = id(o, name, sig); if (!m) return false; const jboolean r = e->CallBooleanMethod(o, m, a...); return good() && r; }
        template <class... A> jobject make(jclass c, const char* sig, A... a) {
            if (!ok || !c) { ok = false; return nullptr; }
            jmethodID m = e->GetMethodID(c, "<init>", sig);
            if (!good()) return nullptr;
            jobject o = e->NewObject(c, m, a...);
            return good() ? o : nullptr;
        }
    };

    void serve() {
        std::lock_guard<std::mutex> g(m_);
        if (fd_ < 0) return;
        JNIEnv* env = activity_->env;  // o deste fio
        if (env->PushLocalFrame(48) != 0) { env->ExceptionClear(); return; }
        Java j{env};
        jobject input = j.get(activity_->clazz, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;", env->NewStringUTF("input_method"));
        if (served_ != order_) {
            served_ = order_;
            tries_ = 0;
            if (on_) open(j, input); else shut(j, input);
        } else if (on_ && view_) {
            look(j, input);
        }
        env->PopLocalFrame(nullptr);
    }

    void open(Java& j, jobject input) {
        JNIEnv* env = j.e;
        const int type = ask_.digits ? 0x2 : 0x1 | 0x4000 | 0x20000;  // números; ou texto, maiúscula no início das frases, com tecla de mudar de linha
        if (!view_) {
            // o ecrã não encolhe quando o teclado aparece
            j.run(j.get(activity_->clazz, "getWindow", "()Landroid/view/Window;"), "setSoftInputMode", "(I)V", jint(0x30));
            jobject v = j.make(j.cls("android/widget/EditText"), "(Landroid/content/Context;)V", activity_->clazz);
            j.run(v, "setImeOptions", "(I)V", jint(0x10000000 | 0x02000000));  // deitado, o teclado não ocupa o ecrã todo
            jobject size = j.make(j.cls("android/view/ViewGroup$LayoutParams"), "(II)V", jint(1), jint(1));
            j.run(activity_->clazz, "addContentView", "(Landroid/view/View;Landroid/view/ViewGroup$LayoutParams;)V", v, size);
            if (!j.ok) return;
            view_ = env->NewGlobalRef(v);
        }
        j.run(view_, "setInputType", "(I)V", jint(type));
        jclass filter = j.cls("android/text/InputFilter");
        jobject limit = j.make(j.cls("android/text/InputFilter$LengthFilter"), "(I)V", jint(ask_.limit));
        if (j.ok) {
            jobjectArray all = env->NewObjectArray(1, filter, limit);
            if (j.good()) j.run(view_, "setFilters", "([Landroid/text/InputFilter;)V", all);
        }
        const std::u16string t = wide(ask_.text);
        jstring s = env->NewString(reinterpret_cast<const jchar*>(t.data()), static_cast<jsize>(t.size()));
        j.run(view_, "setText", "(Ljava/lang/CharSequence;)V", s);
        if (ask_.all) j.run(view_, "selectAll", "()V");
        value_ = ask_.text;
        caret_ = ask_.caret;
        all_ = ask_.all;
        j.yes(view_, "requestFocus", "()Z");
        shown_ = j.yes(input, "showSoftInput", "(Landroid/view/View;I)Z", view_, jint(0));
    }

    void shut(Java& j, jobject input) {
        height_ = 0;
        if (!view_) return;
        j.yes(input, "hideSoftInputFromWindow", "(Landroid/os/IBinder;I)Z", j.get(view_, "getWindowToken", "()Landroid/os/IBinder;"), jint(0));
        j.ok = true;
        j.run(j.get(view_, "getParent", "()Landroid/view/ViewParent;"), "removeView", "(Landroid/view/View;)V", view_);
        j.e->DeleteGlobalRef(view_);
        view_ = nullptr;
    }

    void look(Java& j, jobject input) {
        JNIEnv* env = j.e;
        // logo depois de criado o campo ainda não está ligado ao teclado: insiste-se um segundo
        if (!shown_ && tries_++ < 30) shown_ = j.yes(input, "showSoftInput", "(Landroid/view/View;I)Z", view_, jint(0));
        jstring s = static_cast<jstring>(j.get(j.get(view_, "getText", "()Landroid/text/Editable;"), "toString", "()Ljava/lang/String;"));
        const int a = j.num(view_, "getSelectionStart", "()I"), b = j.num(view_, "getSelectionEnd", "()I");
        if (!j.ok || !s) return;
        const jsize n = env->GetStringLength(s);
        std::u16string t(static_cast<size_t>(n), u'\0');
        env->GetStringRegion(s, 0, n, reinterpret_cast<jchar*>(&t[0]));
        if (!j.good()) return;
        const size_t line = t.find(u'\n');
        const bool done = line != std::u16string::npos;
        if (done) t.erase(line, 1);
        const std::string v = narrow(t);
        const size_t caret = narrow(t.substr(0, std::min(t.size(), static_cast<size_t>(std::max(0, b))))).size();
        const bool all = n > 0 && std::min(a, b) == 0 && std::max(a, b) == n;
        float height = height_;
        if (activity_->sdkVersion >= 30) {
            const int ime = 8;  // WindowInsets.Type.ime()
            jobject in = j.get(view_, "getRootWindowInsets", "()Landroid/view/WindowInsets;");
            jobject box = in ? j.get(in, "getInsets", "(I)Landroid/graphics/Insets;", jint(ime)) : nullptr;
            if (box) {
                jclass c = env->GetObjectClass(box);
                jfieldID f = env->GetFieldID(c, "bottom", "I");
                if (j.good()) height = static_cast<float>(env->GetIntField(box, f));
            }
        }
        if (v == value_ && caret == caret_ && all == all_ && height == height_ && !done) return;
        fresh_ = fresh_ || v != value_ || caret != caret_ || all != all_ || done;
        done_ = done_ || done;
        value_ = v; caret_ = caret; all_ = all; height_ = height;
        ALooper_wake(app_);
    }

    static std::u16string wide(const std::string& s) {
        std::u16string o;
        for (size_t i = 0; i < s.size();) {
            const unsigned char c = static_cast<unsigned char>(s[i]);
            const int more = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
            uint32_t p = more == 0 ? c : more == 1 ? c & 0x1Fu : more == 2 ? c & 0x0Fu : c & 0x07u;
            for (int k = 1; k <= more && i + static_cast<size_t>(k) < s.size(); ++k) p = p << 6 | (static_cast<unsigned char>(s[i + static_cast<size_t>(k)]) & 0x3Fu);
            i += static_cast<size_t>(more) + 1;
            if (p >= 0x10000) { p -= 0x10000; o += static_cast<char16_t>(0xD800 + (p >> 10)); o += static_cast<char16_t>(0xDC00 + (p & 0x3FF)); }
            else o += static_cast<char16_t>(p);
        }
        return o;
    }
    static std::string narrow(const std::u16string& s) {
        std::string o;
        for (size_t i = 0; i < s.size(); ++i) {
            uint32_t p = s[i];
            if (p >= 0xD800 && p < 0xE000) {
                if (p >= 0xDC00 || i + 1 >= s.size() || s[i + 1] < 0xDC00 || s[i + 1] >= 0xE000) continue;  // metade de uma letra
                p = 0x10000 + ((p - 0xD800) << 10) + (s[++i] - 0xDC00u);
            }
            if (p < 0x80) { o += static_cast<char>(p); continue; }
            if (p < 0x800) o += static_cast<char>(0xC0 | p >> 6);
            else {
                if (p < 0x10000) o += static_cast<char>(0xE0 | p >> 12);
                else { o += static_cast<char>(0xF0 | p >> 18); o += static_cast<char>(0x80 | (p >> 12 & 0x3F)); }
                o += static_cast<char>(0x80 | (p >> 6 & 0x3F));
            }
            o += static_cast<char>(0x80 | (p & 0x3F));
        }
        return o;
    }

    ANativeActivity* activity_ = nullptr;
    ALooper* app_ = nullptr;
    int fd_ = -1;
    std::mutex m_;
    // o que a app pediu
    bool on_ = false;
    const typing::Field* field_ = nullptr;
    int serial_ = -1, order_ = 0;
    typing::Field ask_;
    int64_t asked_ = 0, gone_ = 0;
    bool seen_ = false;
    // o que o fio da interface tem
    jobject view_ = nullptr;
    int served_ = 0, tries_ = 0;
    bool shown_ = false, fresh_ = false, done_ = false, all_ = false;
    std::string value_;
    size_t caret_ = 0;
    float height_ = 0;
};

}  // namespace studio::keyboard
