// Ponte JNI da geometria do editor (objeto Kotlin NativeEdit). Incluído no fim de studio_guides_jni.cpp (usa floats()).
#pragma once
#include "studio_edit.hpp"

#define EDFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeEdit_##name

namespace {
bool readQuad(JNIEnv* env, jfloatArray a, studio::edit::Quad* q) {
    if (a == nullptr || env->GetArrayLength(a) < 8) return false;
    env->GetFloatArrayRegion(a, 0, 8, q->data());
    return true;
}
jfloatArray quadOut(JNIEnv* env, const studio::edit::Quad& q) { return floats(env, std::vector<float>(q.begin(), q.end())); }
}  // namespace

EDFN(jboolean, nPointInPolygon)(JNIEnv* env, jclass, jfloat px, jfloat py, jfloatArray xy, jint n) {
    if (xy == nullptr || n < 1 || env->GetArrayLength(xy) < n * 2) return JNI_FALSE;
    std::vector<float> p(static_cast<size_t>(n) * 2);
    env->GetFloatArrayRegion(xy, 0, n * 2, p.data());
    return studio::edit::pointInPolygon(px, py, p.data(), n) ? JNI_TRUE : JNI_FALSE;
}
EDFN(jfloatArray, nEllipse)(JNIEnv* env, jclass, jfloat ax, jfloat ay, jfloat bx, jfloat by, jint steps) {
    return floats(env, studio::edit::ellipse(ax, ay, bx, by, std::max(3, steps)));
}
EDFN(jint, nSupersample)(JNIEnv*, jclass, jint w, jint h, jfloat zoom) { return studio::edit::supersample(w, h, zoom); }
/** (índice, direção, terminou 0/1). */
EDFN(jintArray, nPlaybackStep)(JNIEnv* env, jclass, jint index, jint count, jint mode, jint dir) {
    const studio::edit::Step s = studio::edit::playbackStep(index, count, mode, dir);
    jint r[3] = {s.index, s.direction, s.finished};
    jintArray out = env->NewIntArray(3);
    env->SetIntArrayRegion(out, 0, 3, r);
    return out;
}
/** op: 0 centro (x,y), 1 meio da aresta i, 2 normal exterior da aresta i. */
EDFN(jfloatArray, nQuadPoint)(JNIEnv* env, jclass, jfloatArray qa, jint op, jint i) {
    studio::edit::Quad q;
    if (!readQuad(env, qa, &q)) return floats(env, {0.f, 0.f});
    float x = 0.f, y = 0.f;
    if (op == 0) studio::edit::centroid(q, &x, &y);
    else if (op == 1) studio::edit::edgeMid(q, ((i % 4) + 4) % 4, &x, &y);
    else studio::edit::outwardNormal(q, ((i % 4) + 4) % 4, &x, &y);
    return floats(env, {x, y});
}
EDFN(jfloatArray, nQuadDragEdge)(JNIEnv* env, jclass, jfloatArray qa, jint i, jfloat dx, jfloat dy) {
    studio::edit::Quad q;
    if (!readQuad(env, qa, &q)) return floats(env, {});
    return quadOut(env, studio::edit::dragEdge(q, ((i % 4) + 4) % 4, dx, dy));
}
EDFN(jfloatArray, nQuadRotate)(JNIEnv* env, jclass, jfloatArray qa, jfloat px, jfloat py, jfloat rad) {
    studio::edit::Quad q;
    if (!readQuad(env, qa, &q)) return floats(env, {});
    return quadOut(env, studio::edit::rotate(q, px, py, rad));
}
EDFN(jfloat, nQuadArea)(JNIEnv* env, jclass, jfloatArray qa) {
    studio::edit::Quad q;
    return readQuad(env, qa, &q) ? studio::edit::area(q) : 0.f;
}
/** Quantos dos m pontos (x, y, ...) estão dentro do polígono de n pontos. */
EDFN(jint, nCountInside)(JNIEnv* env, jclass, jfloatArray poly, jint n, jfloatArray pts, jint m) {
    if (poly == nullptr || pts == nullptr || n < 3 || m < 1 || env->GetArrayLength(poly) < n * 2 || env->GetArrayLength(pts) < m * 2) return 0;
    std::vector<float> a(static_cast<size_t>(n) * 2), b(static_cast<size_t>(m) * 2);
    env->GetFloatArrayRegion(poly, 0, n * 2, a.data());
    env->GetFloatArrayRegion(pts, 0, m * 2, b.data());
    int c = 0;
    for (int i = 0; i < m; ++i) if (studio::edit::pointInPolygon(b[2 * i], b[2 * i + 1], a.data(), n)) ++c;
    return c;
}
