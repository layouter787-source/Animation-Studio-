// A nuvem no telemóvel: enviar e trazer os pedaços pela internet do próprio Android (com os certificados dele), e saber se a rede gasta dados móveis.
// Tudo em C++ por JNI. Os pedidos esperam pela resposta: chamam-se dos fios da nuvem, nunca do ecrã. Sem teste no computador.
#pragma once
#include <android/native_activity.h>
#include <algorithm>
#include <string>

#include "studio_cloud.hpp"
#include "studio_java.hpp"

namespace studio::cloudlink {

/** O que se aceita receber de cada vez: um pedaço (kSize) e a folga de uma resposta do servidor. */
constexpr size_t kMost = cloud::kSize + (1u << 20);

/** Um pedido, com bytes nos dois sentidos. Nunca segue para outra página. code 0 = não se chegou lá, ou a resposta veio cortada. */
inline cloud::Reply carry(const cloud::Ask& a) {
    cloud::Reply r;
    if (a.url.compare(0, 8, "https://") != 0) return r;
    JNIEnv* e = java::here();
    java::Frame frame(e, 64);
    if (!frame.ok) return r;
    java::Java j{e};
    jobject link = j.get(j.make(j.cls("java/net/URL"), "(Ljava/lang/String;)V", e->NewStringUTF(a.url.c_str())), "openConnection", "()Ljava/net/URLConnection;");
    j.run(link, "setConnectTimeout", "(I)V", jint(15000));
    j.run(link, "setReadTimeout", "(I)V", jint(60000));
    j.run(link, "setUseCaches", "(Z)V", jboolean(0));
    j.run(link, "setInstanceFollowRedirects", "(Z)V", jboolean(0));
    const auto head = [&](const char* k, const std::string& v) { jstring x = e->NewStringUTF(k), y = e->NewStringUTF(v.c_str()); j.run(link, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V", x, y); e->DeleteLocalRef(x); e->DeleteLocalRef(y); };
    head("User-Agent", "AnimationStudio");
    head("Accept-Encoding", "identity");  // os bytes tal como estão guardados
    for (const auto& [k, v] : a.heads) if (k.find_first_of("\r\n:") == std::string::npos && v.find_first_of("\r\n") == std::string::npos) head(k.c_str(), v);
    j.run(link, "setRequestMethod", "(Ljava/lang/String;)V", e->NewStringUTF(a.method.c_str()));
    constexpr size_t kBite = 65536;
    jbyteArray some = j.ok ? e->NewByteArray(static_cast<jsize>(kBite)) : nullptr;
    if (!j.good() || !some) return r;
    if (a.body) {
        j.run(link, "setDoOutput", "(Z)V", jboolean(1));
        j.run(link, "setFixedLengthStreamingMode", "(I)V", jint(a.body->size()));  // diz o tamanho certo, que vai na assinatura, e não guarda tudo em memória outra vez
        jobject to = j.get(link, "getOutputStream", "()Ljava/io/OutputStream;");
        for (size_t at = 0; j.ok && at < a.body->size(); at += kBite) {
            const jsize n = static_cast<jsize>(std::min(kBite, a.body->size() - at));
            e->SetByteArrayRegion(some, 0, n, reinterpret_cast<const jbyte*>(a.body->data() + at));
            j.run(to, "write", "([BII)V", some, jint(0), jint(n));
        }
        if (j.ok) j.run(to, "close", "()V");
    }
    const int code = j.num(link, "getResponseCode", "()I");
    if (j.ok && code > 0) {
        const int said = j.num(link, "getContentLength", "()I");  // -1 = não disse
        jobject in = code >= 300 && code < 400 ? nullptr : j.get(link, code < 400 ? "getInputStream" : "getErrorStream", "()Ljava/io/InputStream;");
        while (in && j.ok) {
            const int n = j.num(in, "read", "([B)I", some);
            if (!j.ok || n < 0) break;
            const size_t had = r.body.size();
            if (had + static_cast<size_t>(n) > kMost) { j.ok = false; break; }
            r.body.resize(had + static_cast<size_t>(n));
            e->GetByteArrayRegion(some, 0, n, reinterpret_cast<jbyte*>(r.body.data() + had));
        }
        if (j.ok && (said < 0 || !in || static_cast<size_t>(said) == r.body.size())) r.code = code;
    }
    j.ok = true;
    if (link) j.run(link, "disconnect", "()V");
    return r;
}

/** Que rede há: nenhuma, uma que se paga (dados móveis, ou um Wi-Fi marcado como limitado) ou livre. Na dúvida, conta como paga. */
inline cloud::Net net(ANativeActivity* act) {
    JNIEnv* e = java::here();
    java::Frame frame(e, 16);
    if (!frame.ok) return cloud::Net::Metered;
    java::Java j{e};
    jobject cm = j.get(act->clazz, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;", e->NewStringUTF("connectivity"));
    jobject now = j.get(cm, "getActiveNetwork", "()Landroid/net/Network;");
    if (!j.ok) return cloud::Net::Metered;
    if (!now) return cloud::Net::None;
    const bool metered = j.yes(cm, "isActiveNetworkMetered", "()Z");
    return !j.ok || metered ? cloud::Net::Metered : cloud::Net::Free;
}

}  // namespace studio::cloudlink
