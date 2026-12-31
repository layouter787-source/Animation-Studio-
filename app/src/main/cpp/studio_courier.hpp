// Pedidos à internet, pelo próprio Android (com os certificados do telemóvel), em C++ por JNI. Esperam pela resposta: chamam-se de outro fio.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "studio_java.hpp"
#include "studio_pro.hpp"

namespace studio::courier {

/** [body] nulo: só se pede (GET); com ele, POST, ou o que pedir o cabeçalho ":method". Nunca se segue para outra página: o endereço dela vem em Reply::to. */
inline pro::Reply send(const std::string& url, const std::string* body, const pro::Heads& extra) {
    pro::Reply r;
    if (url.compare(0, 8, "https://") != 0) return r;
    JNIEnv* e = java::here();
    java::Frame frame(e, 48);
    if (!frame.ok) return r;
    java::Java j{e};
    jobject link = j.get(j.make(j.cls("java/net/URL"), "(Ljava/lang/String;)V", e->NewStringUTF(url.c_str())), "openConnection", "()Ljava/net/URLConnection;");
    j.run(link, "setConnectTimeout", "(I)V", jint(15000));
    j.run(link, "setReadTimeout", "(I)V", jint(20000));
    j.run(link, "setUseCaches", "(Z)V", jboolean(0));
    j.run(link, "setInstanceFollowRedirects", "(Z)V", jboolean(0));
    std::vector<std::pair<std::string, std::string>> heads{{"Accept", "application/json"}, {"User-Agent", "AnimationStudio"}};
    if (body) heads.emplace_back("Content-Type", "application/json");
    std::string method = body ? "POST" : "GET";
    for (const auto& h : extra) {
        if (h.first == ":method") { if (body && (h.second == "PUT" || h.second == "PATCH" || h.second == "DELETE")) method = h.second; continue; }
        if (h.first.find_first_of("\r\n:") == std::string::npos && h.second.find_first_of("\r\n") == std::string::npos) heads.push_back(h);
    }
    for (const auto& h : heads) j.run(link, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V", e->NewStringUTF(h.first.c_str()), e->NewStringUTF(h.second.c_str()));
    if (body) {
        j.run(link, "setRequestMethod", "(Ljava/lang/String;)V", e->NewStringUTF(method.c_str()));
        j.run(link, "setDoOutput", "(Z)V", jboolean(1));
        jbyteArray out = j.ok ? e->NewByteArray(static_cast<jsize>(body->size())) : nullptr;
        if (!j.good() || !out) return r;
        e->SetByteArrayRegion(out, 0, static_cast<jsize>(body->size()), reinterpret_cast<const jbyte*>(body->data()));
        jobject to = j.get(link, "getOutputStream", "()Ljava/io/OutputStream;");
        j.run(to, "write", "([B)V", out);
        j.run(to, "close", "()V");
    }
    const int code = j.num(link, "getResponseCode", "()I");
    if (j.ok && code > 0) {
        if (jstring to = static_cast<jstring>(j.get(link, "getHeaderField", "(Ljava/lang/String;)Ljava/lang/String;", e->NewStringUTF("Location"))))
            if (const char* p = e->GetStringUTFChars(to, nullptr)) { r.to = p; e->ReleaseStringUTFChars(to, p); }
        jobject in = code >= 300 && code < 400 ? nullptr : j.get(link, code < 400 ? "getInputStream" : "getErrorStream", "()Ljava/io/InputStream;");
        jbyteArray some = in ? e->NewByteArray(8192) : nullptr;
        while (some && j.ok && r.body.size() < (1u << 20)) {
            const int n = j.num(in, "read", "([B)I", some);
            if (!j.ok || n <= 0) break;
            const size_t had = r.body.size();
            r.body.resize(had + static_cast<size_t>(n));
            e->GetByteArrayRegion(some, 0, n, reinterpret_cast<jbyte*>(&r.body[had]));
        }
        if (j.ok) r.code = code;
    }
    j.ok = true;
    if (link) j.run(link, "disconnect", "()V");
    return r;
}
/** Só pede, sem nada que identifique a pessoa. */
inline pro::Reply get(const std::string& url) { return send(url, nullptr, {}); }

}  // namespace studio::courier
