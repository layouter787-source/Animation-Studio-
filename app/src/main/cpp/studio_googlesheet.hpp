// A folha das contas do Google por cima do app (o dono escolheu-a a 01/01/2027). O Android só a dá a quem lhe passe um objeto Java para a resposta,
// por isso há uma peça em Java, a única do app (src/main/folha/Folha.java): pede e devolve o token aqui, por RegisterNatives. Tudo o resto é C++:
// o segredo (nonce) fica na conta, o token vai ao servidor de contas, e sem folha (sem serviços do Google, sem conta no telemóvel, sem o ID do
// cliente) abre-se o navegador como antes. Não há teste no computador disto.
#pragma once
#include <android/native_activity.h>
#include <jni.h>

#include <mutex>
#include <string>
#include <utility>

#include "studio_java.hpp"

#ifndef STUDIO_GOOGLE_CLIENT
// O ID do cliente Web do Google do dono (dado por ele a 01/01/2027; não é segredo, vai dentro de cada token). -DSTUDIO_GOOGLE_CLIENT="" desliga a folha.
#define STUDIO_GOOGLE_CLIENT "980756421990-8fbh88nc2pqk93bp6n540hufb9m531o5.apps.googleusercontent.com"
#endif

namespace studio::googlesheet {

/** O que a folha disse. */
enum class Said : int { None, Token, Quit, NoAccount, Failed };

namespace detail {
inline std::mutex& lock() { static std::mutex m; return m; }
inline Said& said() { static Said s = Said::None; return s; }
inline std::string& token() { static std::string t; return t; }
inline jclass& folha() { static jclass c = nullptr; return c; }
inline void JNICALL arrived(JNIEnv* e, jclass, jstring token, jint erro) {
    std::string t;
    if (token) { const char* s = e->GetStringUTFChars(token, nullptr); if (s) { t = s; e->ReleaseStringUTFChars(token, s); } }
    std::lock_guard<std::mutex> g(lock());
    said() = erro == 0 && !t.empty() ? Said::Token : erro == 1 ? Said::Quit : erro == 2 ? Said::NoAccount : Said::Failed;
    token() = std::move(t);
}
}  // namespace detail

/** Há com que abrir a folha? (O ID do cliente foi posto ao compilar e a peça Java ligou-se.) */
inline bool ready() { return STUDIO_GOOGLE_CLIENT[0] != 0 && detail::folha() != nullptr; }
inline const char* client() { return STUDIO_GOOGLE_CLIENT; }

/** Ao arrancar: encontra a peça Java pelo carregador de classes do app (o do sistema não a vê) e liga-lhe a resposta. */
inline void bind(ANativeActivity* a) {
    if (!client()[0] || detail::folha()) return;
    JNIEnv* e = java::here();
    java::Frame frame(e, 16);
    if (!frame.ok) return;
    java::Java j{e};
    jobject loader = j.get(a->clazz, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject c = loader ? j.get(loader, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;", e->NewStringUTF("com.animationstudio.Folha")) : nullptr;
    if (!c) return;
    const JNINativeMethod m{const_cast<char*>("chegou"), const_cast<char*>("(Ljava/lang/String;I)V"), reinterpret_cast<void*>(&detail::arrived)};
    if (e->RegisterNatives(static_cast<jclass>(c), &m, 1) != 0) { e->ExceptionClear(); return; }
    detail::folha() = static_cast<jclass>(e->NewGlobalRef(c));
}

/** Abre a folha. [nonce]: o sha256 (hex) do segredo que a conta guardou. false = não abriu (use-se o navegador). */
inline bool open(ANativeActivity* a, const std::string& nonce) {
    if (!ready()) return false;
    { std::lock_guard<std::mutex> g(detail::lock()); detail::said() = Said::None; detail::token().clear(); }
    JNIEnv* e = java::here();
    java::Frame frame(e, 8);
    if (!frame.ok) return false;
    jmethodID m = e->GetStaticMethodID(detail::folha(), "abrir", "(Landroid/app/Activity;Ljava/lang/String;Ljava/lang/String;)V");
    if (e->ExceptionCheck() || !m) { e->ExceptionClear(); return false; }
    e->CallStaticVoidMethod(detail::folha(), m, a->clazz, e->NewStringUTF(client()), e->NewStringUTF(nonce.c_str()));
    if (e->ExceptionCheck()) { e->ExceptionClear(); return false; }
    return true;
}

/** O que a folha disse desde a última vez (lê-se uma vez). */
inline Said take(std::string* token) {
    std::lock_guard<std::mutex> g(detail::lock());
    const Said s = std::exchange(detail::said(), Said::None);
    if (token) *token = std::exchange(detail::token(), {});
    return s;
}

}  // namespace studio::googlesheet
