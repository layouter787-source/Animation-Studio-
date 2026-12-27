// Falar com o Android a partir do C++ (JNI): chamadas que não rebentam, e a máquina virtual em qualquer fio.
#pragma once
#include <android/looper.h>
#include <jni.h>

namespace studio::java {

/** O Looper do fio da interface, apanhado ao arrancar. */
inline ALooper*& mainLooper() { static ALooper* l = nullptr; return l; }
inline JavaVM*& machine() { static JavaVM* vm = nullptr; return vm; }

/** O ambiente do fio atual; liga-o à máquina virtual se for preciso, e desliga-o quando o fio acaba. */
inline JNIEnv* here() {
    struct Leave { bool on = false; ~Leave() { if (on && machine()) machine()->DetachCurrentThread(); } };
    static thread_local Leave leave;
    JNIEnv* env = nullptr;
    if (!machine()) return nullptr;
    if (machine()->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK) return env;
    if (machine()->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
    leave.on = true;
    return env;
}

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

/** As referências criadas enquanto existe largam-se todas no fim. */
struct Frame {
    JNIEnv* e;
    bool ok;
    Frame(JNIEnv* env, int n) : e(env), ok(env && env->PushLocalFrame(n) == 0) { if (env && !ok) env->ExceptionClear(); }
    ~Frame() { if (ok) e->PopLocalFrame(nullptr); }
    Frame(const Frame&) = delete;
    Frame& operator=(const Frame&) = delete;
};

}  // namespace studio::java
