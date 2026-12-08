// Ponte JNI da ferramenta Mesh (objeto Kotlin NativeMesh). Incluído no fim de studio_guides_jni.cpp, depois de studio_rig_jni.hpp
// (usa floats(), utf8(), utf8Out() e g_rig). Os keyframes de malha avisam o motor híbrido: um frame com malha conta como pose.
#pragma once
#include <map>
#include <mutex>

#include "studio_mesh.hpp"
#include "studio_skin.hpp"

namespace {
std::mutex g_meshMu;
std::map<jlong, studio::mesh::LayerMesh> g_meshes;

studio::mesh::LayerMesh& meshOf(jlong layer) { return g_meshes[layer]; }
/** Os frames entre o primeiro e o último keyframe de malha têm pose (a malha é interpolada entre eles). */
void rigSync(jlong layer, int a, int b, bool any) {
    std::lock_guard<std::mutex> lk(g_rig.mutex());
    auto* l = g_rig.layer(layer);
    for (int f = 0; f < l->frameCount(); ++f) l->setMesh(f, any && f >= a && f <= b);
}
void syncFromMesh(jlong layer) {
    int a = 0, b = -1;
    bool any;
    {
        std::lock_guard<std::mutex> lk(g_meshMu);
        any = meshOf(layer).span(&a, &b);
    }
    rigSync(layer, a, b, any);
}
}  // namespace

#define MFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeMesh_##name
#define MLOCK std::lock_guard<std::mutex> mlk(g_meshMu)

MFN(void, nClear)(JNIEnv*, jclass, jlong layer) { MLOCK; g_meshes.erase(layer); }

/** Draw Mesh: xy = contorno (n pontos). Devolve o nº de pontos da malha. */
MFN(jint, nOutline)(JNIEnv* env, jclass, jlong layer, jfloatArray xy, jint n, jfloat spacing) {
    if (xy == nullptr || n < 3 || env->GetArrayLength(xy) < n * 2) return 0;
    std::vector<jfloat> a(static_cast<size_t>(n) * 2);
    env->GetFloatArrayRegion(xy, 0, n * 2, a.data());
    std::vector<studio::mesh::P> o(static_cast<size_t>(n));
    for (jint i = 0; i < n; ++i) o[static_cast<size_t>(i)] = {a[2 * i], a[2 * i + 1]};
    MLOCK;
    auto& m = meshOf(layer);
    m.keys.clear();
    return m.mesh.fromOutline(o, spacing);
}
/** Generate Mesh: pixels ARGB (w*h) do desenho; só o alfa conta. */
MFN(jint, nGenerate)(JNIEnv* env, jclass, jlong layer, jintArray argb, jint w, jint h, jfloat spacing) {
    if (argb == nullptr || w <= 0 || h <= 0 || env->GetArrayLength(argb) < w * h) return 0;
    std::vector<jint> px(static_cast<size_t>(w) * h);
    env->GetIntArrayRegion(argb, 0, w * h, px.data());
    std::vector<uint8_t> alpha(px.size());
    for (size_t i = 0; i < px.size(); ++i) alpha[i] = static_cast<uint8_t>((static_cast<uint32_t>(px[i]) >> 24) & 0xFF);
    MLOCK;
    auto& m = meshOf(layer);
    m.keys.clear();
    return m.mesh.fromMask(alpha.data(), w, h, spacing);
}
MFN(jint, nSmudge)(JNIEnv*, jclass, jlong layer, jfloat cx, jfloat cy, jfloat r, jfloat strength, jfloat dx, jfloat dy) {
    MLOCK;
    return meshOf(layer).mesh.smudge(cx, cy, r, strength, dx, dy);
}
MFN(jint, nCut)(JNIEnv*, jclass, jlong layer, jfloat x0, jfloat y0, jfloat x1, jfloat y1) {
    MLOCK;
    return meshOf(layer).mesh.cut(x0, y0, x1, y1);
}
MFN(void, nReset)(JNIEnv*, jclass, jlong layer) { MLOCK; meshOf(layer).mesh.reset(); }

MFN(jboolean, nKey)(JNIEnv*, jclass, jlong layer, jint frame) {
    bool ok;
    { MLOCK; ok = meshOf(layer).setKey(frame); }
    if (ok) syncFromMesh(layer);
    return ok ? JNI_TRUE : JNI_FALSE;
}
MFN(jboolean, nRemoveKey)(JNIEnv*, jclass, jlong layer, jint frame) {
    bool ok;
    { MLOCK; ok = meshOf(layer).removeKey(frame); }
    if (ok) syncFromMesh(layer);
    return ok ? JNI_TRUE : JNI_FALSE;
}
MFN(jboolean, nPose)(JNIEnv*, jclass, jlong layer, jint frame) { MLOCK; return meshOf(layer).poseAt(frame) ? JNI_TRUE : JNI_FALSE; }

/** Imagem deformada pela malha na pose atual. */
MFN(jintArray, nWarp)(JNIEnv* env, jclass, jlong layer, jintArray argb, jint w, jint h) {
    if (argb == nullptr || w <= 0 || h <= 0 || env->GetArrayLength(argb) < w * h) return nullptr;
    std::vector<jint> src(static_cast<size_t>(w) * h), dst(src.size());
    env->GetIntArrayRegion(argb, 0, w * h, src.data());
    {
        MLOCK;
        meshOf(layer).mesh.warp(reinterpret_cast<const uint32_t*>(src.data()), w, h, reinterpret_cast<uint32_t*>(dst.data()));
    }
    jintArray out = env->NewIntArray(w * h);
    env->SetIntArrayRegion(out, 0, w * h, dst.data());
    return out;
}
/** Posições atuais dos pontos: x0,y0,x1,y1,... (para desenhar a malha). */
MFN(jfloatArray, nPoints)(JNIEnv* env, jclass, jlong layer) {
    std::vector<float> o;
    {
        MLOCK;
        for (const auto& p : meshOf(layer).mesh.cur) { o.push_back(p.x); o.push_back(p.y); }
    }
    return floats(env, o);
}
/** Triângulos: a,b,c,... (índices dos pontos). */
MFN(jintArray, nTriangles)(JNIEnv* env, jclass, jlong layer) {
    std::vector<jint> o;
    {
        MLOCK;
        for (const auto& t : meshOf(layer).mesh.tris) { o.push_back(t.a); o.push_back(t.b); o.push_back(t.c); }
    }
    jintArray r = env->NewIntArray(static_cast<jsize>(o.size()));
    if (!o.empty()) env->SetIntArrayRegion(r, 0, static_cast<jsize>(o.size()), o.data());
    return r;
}
MFN(jbyteArray, nToText)(JNIEnv* env, jclass, jlong layer) {
    std::string s;
    { MLOCK; s = meshOf(layer).toText(); }
    return utf8Out(env, s);
}
MFN(jboolean, nFromText)(JNIEnv* env, jclass, jlong layer, jbyteArray text) {
    const std::string t = utf8(env, text);
    MLOCK;
    return meshOf(layer).fromText(t) ? JNI_TRUE : JNI_FALSE;
}

/** Skinning: põe os pontos da malha na pose dos ossos do layer no frame dado (a partir do repouso). Falso se não há ossos ou malha. */
MFN(jboolean, nSkin)(JNIEnv*, jclass, jlong layer, jint frame) {
    std::vector<studio::rig::World> rp, cp;
    std::vector<studio::rig::Bone> bones;
    std::vector<studio::rig::WeightStamp> weights;
    {
        std::lock_guard<std::mutex> lk(g_rig.mutex());
        auto* l = g_rig.layer(layer, false);
        if (l == nullptr || !l->hasBones()) return JNI_FALSE;
        rp = l->pose(frame, false);
        cp = l->pose(frame);
        bones = l->bones();
        weights = l->weightStamps();
    }
    MLOCK;
    auto& m = meshOf(layer).mesh;
    if (m.empty()) return JNI_FALSE;
    std::vector<studio::mesh::P> out;
    if (!studio::skin::pose(m.rest, rp, cp, bones, weights, out)) return JNI_FALSE;
    m.cur = out;
    return JNI_TRUE;
}

/** O layer tem ossos? (usado ao criar frames: camadas com ossos continuam o desenho do frame anterior). */
extern "C" JNIEXPORT jboolean JNICALL Java_com_animationstudio_domain_NativeRig_nHasBones(JNIEnv*, jclass, jlong layer) {
    std::lock_guard<std::mutex> lk(g_rig.mutex());
    auto* l = g_rig.layer(layer, false);
    return (l != nullptr && l->hasBones()) ? JNI_TRUE : JNI_FALSE;
}
extern "C" JNIEXPORT jboolean JNICALL Java_com_animationstudio_domain_NativeRig_nPoseShift(JNIEnv*, jclass, jlong layer, jint bone, jint frame, jfloat dx, jfloat dy) {
    std::lock_guard<std::mutex> lk(g_rig.mutex());
    return g_rig.layer(layer)->poseShift(bone, frame, dx, dy) ? JNI_TRUE : JNI_FALSE;
}
