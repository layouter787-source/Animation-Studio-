// A conta no Android, por JNI: a marca desta instalação, o nome do telemóvel, abrir o Google no navegador do telemóvel (o Google não deixa entrar
// num navegador embutido) e receber a volta dele por animationstudio://entrar. A volta chega numa janela à parte (como os ficheiros de outras
// apps): guarda-se num ficheiro e chama-se a app, que a lê ao voltar à frente. Não há teste no computador disto.
#pragma once
#include <android/native_activity.h>

#include <cstdio>
#include <string>

#include "studio_account.hpp"
#include "studio_gallery.hpp"
#include "studio_java.hpp"
#include "studio_seal.hpp"

namespace studio::door {

/** A marca desta instalação: o ANDROID_ID (próprio desta app neste telemóvel) misturado, para não ir para fora tal como o Android o dá. */
inline std::string device(ANativeActivity* a) {
    JNIEnv* e = java::here();
    java::Frame frame(e, 16);
    if (!frame.ok) return {};
    java::Java j{e};
    jobject resolver = j.get(a->clazz, "getContentResolver", "()Landroid/content/ContentResolver;");
    jclass secure = j.cls("android/provider/Settings$Secure");
    if (!resolver || !secure) return {};
    jmethodID m = e->GetStaticMethodID(secure, "getString", "(Landroid/content/ContentResolver;Ljava/lang/String;)Ljava/lang/String;");
    if (!j.good() || !m) return {};
    jobject s = e->CallStaticObjectMethod(secure, m, resolver, e->NewStringUTF("android_id"));
    if (!j.good()) return {};
    const std::string id = gallery::textOf(j, s);
    return id.empty() ? std::string() : seal::sha256hex("animation-studio:" + id);
}
/** A pessoa pediu ao Android para tirar as animações (Acessibilidade ou Opções de programador: escala das animações a 0)? */
inline bool still(ANativeActivity* a) {
    JNIEnv* e = java::here();
    java::Frame frame(e, 8);
    if (!frame.ok) return false;
    java::Java j{e};
    jobject resolver = j.get(a->clazz, "getContentResolver", "()Landroid/content/ContentResolver;");
    jclass global = j.cls("android/provider/Settings$Global");
    if (!resolver || !global) return false;
    jmethodID m = e->GetStaticMethodID(global, "getFloat", "(Landroid/content/ContentResolver;Ljava/lang/String;F)F");
    if (!j.good() || !m) return false;
    const jfloat v = e->CallStaticFloatMethod(global, m, resolver, e->NewStringUTF("animator_duration_scale"), 1.f);
    return j.good() && v == 0.f;
}
/** O modelo do telemóvel, para a pessoa se orientar se um dia o vir. */
inline std::string model() {
    JNIEnv* e = java::here();
    java::Frame frame(e, 8);
    if (!frame.ok) return {};
    java::Java j{e};
    jclass b = j.cls("android/os/Build");
    if (!b) return {};
    jfieldID f = e->GetStaticFieldID(b, "MODEL", "Ljava/lang/String;");
    if (!j.good() || !f) return {};
    return gallery::textOf(j, e->GetStaticObjectField(b, f));
}
/** Abre [url] no navegador do telemóvel, fora da app. */
inline void outside(ANativeActivity* a, const std::string& url) {
    if (url.compare(0, 8, "https://") != 0) return;
    JNIEnv* e = java::here();
    java::Frame frame(e, 16);
    if (!frame.ok) return;
    java::Java j{e};
    jobject uri = gallery::parse(j, url);
    jobject intent = uri ? j.make(j.cls("android/content/Intent"), "(Ljava/lang/String;Landroid/net/Uri;)V", e->NewStringUTF("android.intent.action.VIEW"), uri) : nullptr;
    if (!intent) return;
    j.get(intent, "addFlags", "(I)Landroid/content/Intent;", jint(0x10000000));  // FLAG_ACTIVITY_NEW_TASK
    j.run(a->clazz, "startActivity", "(Landroid/content/Intent;)V", intent);
}
/** O endereço com que esta janela se abriu, se for a volta do Google; vazio se não for. */
inline std::string comeBack(ANativeActivity* a) {
    java::machine() = a->vm;
    JNIEnv* e = java::here();
    java::Frame frame(e, 16);
    if (!frame.ok) return {};
    java::Java j{e};
    jobject intent = j.get(a->clazz, "getIntent", "()Landroid/content/Intent;");
    const std::string data = intent ? gallery::textOf(j, j.get(intent, "getDataString", "()Ljava/lang/String;")) : std::string();
    return data.compare(0, std::char_traits<char>::length(pro::kComeBack), pro::kComeBack) == 0 && data.size() < 2048 ? data : std::string();
}
/** Guarda a volta para a app a ler, e chama-a. Corre na janela à parte, que depois se fecha. */
inline void deliver(ANativeActivity* a, const std::string& url, const std::string& file) {
    const std::string part = file + ".novo";
    if (std::FILE* f = std::fopen(part.c_str(), "wb")) {
        const bool ok = std::fputs(url.c_str(), f) >= 0;
        if (std::fclose(f) == 0 && ok) std::rename(part.c_str(), file.c_str());
    }
    JNIEnv* e = java::here();
    java::Frame frame(e, 16);
    if (frame.ok) {
        java::Java j{e};
        jobject package = j.get(a->clazz, "getPackageName", "()Ljava/lang/String;");
        jobject manager = j.get(a->clazz, "getPackageManager", "()Landroid/content/pm/PackageManager;");
        jobject app = j.get(manager, "getLaunchIntentForPackage", "(Ljava/lang/String;)Landroid/content/Intent;", package);
        if (app) j.run(a->clazz, "startActivity", "(Landroid/content/Intent;)V", app);  // traz para a frente a que já estiver aberta
    }
    ANativeActivity_finish(a);
}
/** A volta que ficou guardada, uma vez (o ficheiro apaga-se). */
inline std::string take(const std::string& file) {
    std::string url;
    if (std::FILE* f = std::fopen(file.c_str(), "rb")) {
        char b[2048];
        const size_t n = std::fread(b, 1, sizeof b - 1, f);
        url.assign(b, n);
        std::fclose(f);
        std::remove(file.c_str());
    }
    return url;
}

}  // namespace studio::door
