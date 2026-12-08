// Ponte JNI da seleção por máscara (objeto Kotlin NativeSelect). Incluído no fim de studio_guides_jni.cpp, que já tem floats().
// Máscaras = jbyteArray de w·h bytes (0 fora, 1 dentro), por linhas.
#pragma once
#include "studio_select.hpp"

#define SFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeSelect_##name

namespace {
studio::sel::Mask readMask(JNIEnv* env, jbyteArray a, jint count) {
    studio::sel::Mask m;
    if (a == nullptr || count <= 0 || env->GetArrayLength(a) < count) return m;
    m.resize(static_cast<size_t>(count));
    env->GetByteArrayRegion(a, 0, count, reinterpret_cast<jbyte*>(m.data()));
    return m;
}
jbyteArray bytes(JNIEnv* env, const studio::sel::Mask& m) {
    jbyteArray r = env->NewByteArray(static_cast<jsize>(m.size()));
    if (!m.empty()) env->SetByteArrayRegion(r, 0, static_cast<jsize>(m.size()), reinterpret_cast<const jbyte*>(m.data()));
    return r;
}
bool okSize(jint w, jint h) { return w > 0 && h > 0 && static_cast<long long>(w) * h <= 64LL * 1024 * 1024; }
}  // namespace

/** Retângulo ou elipse (ellipse != 0) com cantos em unidades da folha, numa grelha w·h de células de 1/k. */
SFN(jbyteArray, nShape)(JNIEnv* env, jclass, jint w, jint h, jint k, jfloat x0, jfloat y0, jfloat x1, jfloat y1, jint ellipse) {
    if (!okSize(w, h)) return bytes(env, {});
    return bytes(env, studio::sel::shape(w, h, k, x0, y0, x1, y1, ellipse != 0));
}

/** Polígono (x, y, ... em unidades da folha) com a regra do enrolamento. */
SFN(jbyteArray, nPolygon)(JNIEnv* env, jclass, jint w, jint h, jint k, jfloatArray xy, jint n) {
    if (!okSize(w, h) || xy == nullptr || n < 3 || env->GetArrayLength(xy) < n * 2) return bytes(env, {});
    std::vector<float> p(static_cast<size_t>(n) * 2);
    env->GetFloatArrayRegion(xy, 0, n * 2, p.data());
    return bytes(env, studio::sel::polygon(w, h, k, p.data(), n));
}

/** Varinha mágica sobre píxeis ARGB (w·h); (sx, sy) em células. */
SFN(jbyteArray, nWand)(JNIEnv* env, jclass, jintArray argb, jint w, jint h, jint sx, jint sy, jint tol, jint contiguous) {
    if (!okSize(w, h) || argb == nullptr || env->GetArrayLength(argb) < w * h) return bytes(env, {});
    std::vector<uint32_t> px(static_cast<size_t>(w) * static_cast<size_t>(h));
    env->GetIntArrayRegion(argb, 0, w * h, reinterpret_cast<jint*>(px.data()));
    return bytes(env, studio::sel::wand(px.data(), w, h, sx, sy, tol, contiguous != 0));
}

/** op: 0 substituir, 1 somar, 2 subtrair, 3 intersetar. */
SFN(jbyteArray, nCombine)(JNIEnv* env, jclass, jbyteArray a, jbyteArray b, jint count, jint op) {
    return bytes(env, studio::sel::combine(readMask(env, a, count), readMask(env, b, count), op));
}

SFN(jbyteArray, nInvert)(JNIEnv* env, jclass, jbyteArray a, jint count) {
    return bytes(env, studio::sel::invert(readMask(env, a, count)));
}

/** r > 0 expande, r < 0 contrai (em células). */
SFN(jbyteArray, nResize)(JNIEnv* env, jclass, jbyteArray a, jint w, jint h, jint r) {
    if (!okSize(w, h)) return bytes(env, {});
    return bytes(env, studio::sel::resize(readMask(env, a, w * h), w, h, r));
}

SFN(jbyteArray, nSmooth)(JNIEnv* env, jclass, jbyteArray a, jint w, jint h, jint r) {
    if (!okSize(w, h)) return bytes(env, {});
    return bytes(env, studio::sel::smooth(readMask(env, a, w * h), w, h, r));
}

/** Caixa [x0, x1) × [y0, y1) em células e número de células selecionadas: (x0, y0, x1, y1, count); count pode estourar int, por isso vem saturado. */
SFN(jintArray, nBounds)(JNIEnv* env, jclass, jbyteArray a, jint w, jint h) {
    jint r[5] = {0, 0, 0, 0, 0};
    if (okSize(w, h)) {
        const studio::sel::Box b = studio::sel::bounds(readMask(env, a, w * h), w, h);
        r[0] = b.x0; r[1] = b.y0; r[2] = b.x1; r[3] = b.y1;
        r[4] = b.count > 2147483647LL ? 2147483647 : static_cast<jint>(b.count);
    }
    jintArray out = env->NewIntArray(5);
    env->SetIntArrayRegion(out, 0, 5, r);
    return out;
}

SFN(jbyteArray, nCrop)(JNIEnv* env, jclass, jbyteArray a, jint w, jint h, jint x0, jint y0, jint x1, jint y1) {
    if (!okSize(w, h)) return bytes(env, {});
    return bytes(env, studio::sel::crop(readMask(env, a, w * h), w, h, x0, y0, x1, y1));
}

/** Contorno em segmentos (x0, y0, x1, y1, ...) em unidades da folha. */
SFN(jfloatArray, nOutline)(JNIEnv* env, jclass, jbyteArray a, jint w, jint h, jint k) {
    if (!okSize(w, h)) return floats(env, {});
    return floats(env, studio::sel::outline(readMask(env, a, w * h), w, h, k));
}
