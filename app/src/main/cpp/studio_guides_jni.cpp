// Ponte JNI das réguas (objeto Kotlin NativeGuides). A geometria está em studio_guides.hpp.
#include <jni.h>

#include <vector>

#include "studio_guides.hpp"

#define GFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeGuides_##name

namespace {
jfloatArray floats(JNIEnv* env, const std::vector<float>& o) {
    jfloatArray r = env->NewFloatArray(static_cast<jsize>(o.size()));
    if (!o.empty()) env->SetFloatArrayRegion(r, 0, static_cast<jsize>(o.size()), o.data());
    return r;
}
/** params: kind, cx, cy, a, b, rot, count. */
studio::guides::Guide readGuide(JNIEnv* env, jfloatArray params) {
    studio::guides::Guide g;
    if (params == nullptr || env->GetArrayLength(params) < 7) return g;
    jfloat p[7];
    env->GetFloatArrayRegion(params, 0, 7, p);
    g.kind = static_cast<int>(p[0]); g.cx = p[1]; g.cy = p[2]; g.a = p[3]; g.b = p[4]; g.rot = p[5]; g.count = static_cast<int>(p[6]);
    return g;
}
}  // namespace

/** Ponto do contorno da régua mais próximo de (x, y): out = x, y, distância. */
GFN(void, nGuideSnap)(JNIEnv* env, jclass, jfloatArray params, jfloat x, jfloat y, jfloatArray out) {
    if (out == nullptr || env->GetArrayLength(out) < 3) return;
    float ox = x, oy = y, d = 0.f;
    studio::guides::snap(readGuide(env, params), x, y, &ox, &oy, &d);
    jfloat r[3] = {ox, oy, d};
    env->SetFloatArrayRegion(out, 0, 3, r);
}
/** Cópias espelhadas do traço (sem o original), uma a seguir à outra, n pontos cada. */
GFN(jfloatArray, nGuideMirror)(JNIEnv* env, jclass, jfloatArray params, jfloatArray xy, jint n) {
    if (xy == nullptr || n <= 0 || env->GetArrayLength(xy) < n * 2) return floats(env, {});
    std::vector<jfloat> a(static_cast<size_t>(n) * 2);
    env->GetFloatArrayRegion(xy, 0, n * 2, a.data());
    return floats(env, studio::guides::mirror(readGuide(env, params), a.data(), n));
}
/** Contorno da ferramenta de apoio (1 linha, 2 retângulo, 3 quadrado, 4 elipse, 5 círculo). */
GFN(jfloatArray, nShapeFromDrag)(JNIEnv* env, jclass, jint kind, jfloat x0, jfloat y0, jfloat x1, jfloat y1, jfloat step) {
    return floats(env, studio::guides::shape(kind, x0, y0, x1, y1, step));
}
