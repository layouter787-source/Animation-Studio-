// Ponte JNI do traço (objeto Kotlin NativeStroke). Incluído no fim de studio_guides_jni.cpp (usa floats()).
#pragma once
#include "studio_smooth.hpp"

extern "C" JNIEXPORT jfloatArray JNICALL Java_com_animationstudio_domain_NativeStroke_nSmooth(JNIEnv* env, jclass, jfloatArray pts, jint n, jfloat amount) {
    if (pts == nullptr || n < 1 || env->GetArrayLength(pts) < n * 4) return floats(env, {});
    std::vector<float> p(static_cast<size_t>(n) * 4);
    env->GetFloatArrayRegion(pts, 0, n * 4, p.data());
    return floats(env, studio::smooth::smooth(p, amount));
}
