// Ponte JNI da câmera (objeto Kotlin NativeCamera). Incluído no fim de studio_guides_jni.cpp, que já tem o auxiliar floats().
// Listas planas: keyframes com kKeyStride números cada, tremores com kShakeStride (ver studio_camera.hpp).
#pragma once
#include "studio_camera.hpp"

#define CFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeCamera_##name

namespace {
std::vector<float> readFloats(JNIEnv* env, jfloatArray a, jint count) {
    std::vector<float> v;
    if (a == nullptr || count <= 0 || env->GetArrayLength(a) < count) return v;
    v.resize(static_cast<size_t>(count));
    env->GetFloatArrayRegion(a, 0, count, v.data());
    return v;
}
std::vector<studio::camera::Key> readKeys(JNIEnv* env, jfloatArray a, jint n) {
    const std::vector<float> v = readFloats(env, a, n * studio::camera::kKeyStride);
    if (v.empty()) return {};
    return studio::camera::keysFromFlat(v.data(), n);
}
}  // namespace

/**
 * Câmera final (keyframes + tremores) na posição [pos]. out (18): cx, cy, zoom, rot, afim folha→saída (a, b, c, d, tx, ty) e
 * os 4 cantos do enquadramento na folha (8 números).
 */
CFN(void, nEval)(JNIEnv* env, jclass, jfloatArray keys, jint n, jfloatArray shakes, jint ns, jfloat pos, jfloat fps, jfloat sw, jfloat sh, jfloatArray out) {
    if (out == nullptr || env->GetArrayLength(out) < 18) return;
    const auto K = readKeys(env, keys, n);
    const std::vector<float> sv = readFloats(env, shakes, ns * studio::camera::kShakeStride);
    const std::vector<studio::camera::Shake> S = sv.empty() ? std::vector<studio::camera::Shake>{} : studio::camera::shakesFromFlat(sv.data(), ns);
    const studio::camera::State s = studio::camera::eval(K, S, pos, fps, sw, sh);
    const studio::Affine a = studio::camera::outputAffine(s, sw, sh);
    const std::vector<float> c = studio::camera::corners(s, sw, sh);
    jfloat r[18] = {s.cx, s.cy, s.zoom, s.rot, a.a, a.b, a.c, a.d, a.tx, a.ty, 0, 0, 0, 0, 0, 0, 0, 0};
    for (size_t i = 0; i < c.size() && i < 8; ++i) r[10 + i] = c[i];
    env->SetFloatArrayRegion(out, 0, 18, r);
}

/** Afim e cantos de um estado solto (sem keyframes nem tremor). out (14): a, b, c, d, tx, ty e os 8 números dos cantos. */
CFN(void, nState)(JNIEnv* env, jclass, jfloat cx, jfloat cy, jfloat zoom, jfloat rot, jfloat sw, jfloat sh, jfloatArray out) {
    if (out == nullptr || env->GetArrayLength(out) < 14) return;
    studio::camera::State s{cx, cy, studio::camera::safeZoom(zoom), rot};
    const studio::Affine a = studio::camera::outputAffine(s, sw, sh);
    const std::vector<float> c = studio::camera::corners(s, sw, sh);
    jfloat r[14] = {a.a, a.b, a.c, a.d, a.tx, a.ty, 0, 0, 0, 0, 0, 0, 0, 0};
    for (size_t i = 0; i < c.size() && i < 8; ++i) r[6 + i] = c[i];
    env->SetFloatArrayRegion(out, 0, 14, r);
}

/** Pontos (x, y, ...) da trajetória do centro, [perSegment] por troço. */
CFN(jfloatArray, nPath)(JNIEnv* env, jclass, jfloatArray keys, jint n, jint perSegment) {
    return floats(env, studio::camera::pathPoints(readKeys(env, keys, n), perSegment));
}

/** Suaviza os keyframes com posição em [from, to]; devolve a lista plana nova (mesmo número de keyframes). */
CFN(jfloatArray, nSmooth)(JNIEnv* env, jclass, jfloatArray keys, jint n, jfloat from, jfloat to, jint radius) {
    return floats(env, studio::camera::keysToFlat(studio::camera::smoothRange(readKeys(env, keys, n), from, to, radius)));
}

/** Simplifica os keyframes com posição em [from, to]; devolve a lista plana nova (pode ter menos keyframes). */
CFN(jfloatArray, nSimplify)(JNIEnv* env, jclass, jfloatArray keys, jint n, jfloat from, jfloat to, jfloat tol, jfloat scale) {
    return floats(env, studio::camera::keysToFlat(studio::camera::simplifyRange(readKeys(env, keys, n), from, to, tol, scale)));
}

/** Progressão (0..1, pode passar) de uma curva cubic-bezier ao tempo t: para desenhar as curvas no painel. */
CFN(jfloat, nEase)(JNIEnv*, jclass, jint interp, jfloat x1, jfloat y1, jfloat x2, jfloat y2, jfloat t) {
    studio::camera::Key k;
    k.interp = interp; k.bx1 = x1; k.by1 = y1; k.bx2 = x2; k.by2 = y2;
    return studio::camera::ease(k, t);
}
