// Um pedido à internet, pelo próprio Android (com os certificados do telemóvel), em C++ por JNI. Espera pela resposta: chama-se de outro fio.
#pragma once
#include <string>

#include "studio_java.hpp"
#include "studio_pro.hpp"

namespace studio::courier {

inline pro::Reply post(const std::string& url, const std::string& body) {
    pro::Reply r;
    if (url.compare(0, 8, "https://") != 0) return r;
    JNIEnv* e = java::here();
    java::Frame frame(e, 32);
    if (!frame.ok) return r;
    java::Java j{e};
    jobject link = j.get(j.make(j.cls("java/net/URL"), "(Ljava/lang/String;)V", e->NewStringUTF(url.c_str())), "openConnection", "()Ljava/net/URLConnection;");
    j.run(link, "setRequestMethod", "(Ljava/lang/String;)V", e->NewStringUTF("POST"));
    j.run(link, "setConnectTimeout", "(I)V", jint(15000));
    j.run(link, "setReadTimeout", "(I)V", jint(20000));
    j.run(link, "setDoOutput", "(Z)V", jboolean(1));
    j.run(link, "setInstanceFollowRedirects", "(Z)V", jboolean(0));
    for (const auto& h : {std::make_pair("Content-Type", "application/json"), std::make_pair("Accept", "application/json"), std::make_pair("User-Agent", "AnimationStudio")})
        j.run(link, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V", e->NewStringUTF(h.first), e->NewStringUTF(h.second));
    if (!j.ok) return r;
    jbyteArray out = e->NewByteArray(static_cast<jsize>(body.size()));
    if (!j.good() || !out) return r;
    e->SetByteArrayRegion(out, 0, static_cast<jsize>(body.size()), reinterpret_cast<const jbyte*>(body.data()));
    jobject to = j.get(link, "getOutputStream", "()Ljava/io/OutputStream;");
    j.run(to, "write", "([B)V", out);
    j.run(to, "close", "()V");
    const int code = j.num(link, "getResponseCode", "()I");
    if (j.ok && code > 0) {
        jobject in = j.get(link, code < 400 ? "getInputStream" : "getErrorStream", "()Ljava/io/InputStream;");
        jbyteArray some = in ? e->NewByteArray(8192) : nullptr;
        while (some && j.ok && r.body.size() < (1u << 20)) {
            const int n = j.num(in, "read", "([B)I", some);
            if (!j.ok || n <= 0) break;
            const size_t had = r.body.size();
            r.body.resize(had + static_cast<size_t>(n));
            e->GetByteArrayRegion(some, 0, n, reinterpret_cast<jbyte*>(&r.body[had]));
        }
        if (j.ok || code == 204) r.code = code;
        j.ok = true;
    }
    j.ok = true;
    if (link) j.run(link, "disconnect", "()V");
    return r;
}

}  // namespace studio::courier
