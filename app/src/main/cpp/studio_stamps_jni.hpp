// Ponte JNI dos carimbos procedurais (objeto Kotlin NativeStamps). Incluído no fim de studio_guides_jni.cpp (usa floats()).
#pragma once
#include "studio_stamps.hpp"

extern "C" JNIEXPORT jbyteArray JNICALL Java_com_animationstudio_domain_NativeStamps_nGenerate(JNIEnv* env, jclass, jint kind, jint size, jint seed) {
    const auto m = studio::stamps::generate(kind, size, static_cast<uint32_t>(seed));
    jbyteArray out = env->NewByteArray(static_cast<jsize>(m.size()));
    if (out != nullptr) env->SetByteArrayRegion(out, 0, static_cast<jsize>(m.size()), reinterpret_cast<const jbyte*>(m.data()));
    return out;
}

// params: kind, size, spacing, sizeJitter, rotJitter, scatter, alpha, followPath(0/1), seed. Devolve blocos de 6: x, y, tamanho, rotação, alfa, variante.
extern "C" JNIEXPORT jfloatArray JNICALL Java_com_animationstudio_domain_NativeStamps_nPlace(JNIEnv* env, jclass, jfloatArray pts, jint n, jfloatArray params) {
    if (pts == nullptr || params == nullptr || n < 1 || env->GetArrayLength(pts) < n * 3 || env->GetArrayLength(params) < 9) return floats(env, {});
    std::vector<float> p(static_cast<size_t>(n) * 3);
    env->GetFloatArrayRegion(pts, 0, n * 3, p.data());
    float q[9];
    env->GetFloatArrayRegion(params, 0, 9, q);
    studio::stamps::Params pr;
    pr.kind = static_cast<int>(q[0]); pr.size = q[1]; pr.spacing = std::max(0.02f, q[2]); pr.sizeJitter = q[3]; pr.rotJitter = q[4];
    pr.scatter = q[5]; pr.alpha = q[6]; pr.followPath = q[7] > 0.5f; pr.seed = static_cast<uint32_t>(static_cast<int>(q[8]));
    const auto v = studio::stamps::place(p.data(), n, pr);
    std::vector<float> o;
    o.reserve(v.size() * 6);
    for (const auto& s : v) { o.push_back(s.x); o.push_back(s.y); o.push_back(s.size); o.push_back(s.rot); o.push_back(s.alpha); o.push_back(static_cast<float>(s.variant)); }
    return floats(env, o);
}
