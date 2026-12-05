// Ponte JNI do motor híbrido (objeto Kotlin NativeRig). Incluído no fim de studio_guides_jni.cpp (usa floats()).
#pragma once
#include <string>

#include "studio_rig.hpp"

namespace {
studio::rig::Rig g_rig;

std::string utf8(JNIEnv* env, jbyteArray a) {
    if (a == nullptr) return {};
    const jsize n = env->GetArrayLength(a);
    std::string s(static_cast<size_t>(n), '\0');
    if (n > 0) env->GetByteArrayRegion(a, 0, n, reinterpret_cast<jbyte*>(&s[0]));
    return s;
}
jbyteArray utf8Out(JNIEnv* env, const std::string& s) {
    jbyteArray out = env->NewByteArray(static_cast<jsize>(s.size()));
    if (out != nullptr && !s.empty()) env->SetByteArrayRegion(out, 0, static_cast<jsize>(s.size()), reinterpret_cast<const jbyte*>(s.data()));
    return out;
}
}  // namespace

#define RFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeRig_##name
#define RLOCK std::lock_guard<std::mutex> lk(g_rig.mutex())

RFN(void, nRemoveLayer)(JNIEnv*, jclass, jlong layer) { RLOCK; g_rig.remove(layer); }
RFN(void, nSetFrames)(JNIEnv*, jclass, jlong layer, jint n) { RLOCK; g_rig.layer(layer)->setFrameCount(n); }
RFN(jint, nAddBone)(JNIEnv* env, jclass, jlong layer, jint parent, jbyteArray name, jbyteArray region, jfloat rx, jfloat ry, jfloat rot, jfloat len) {
    const std::string n = utf8(env, name), r = utf8(env, region);
    RLOCK;
    return g_rig.layer(layer)->addBone(parent, n, r, rx, ry, rot, len);
}
RFN(jboolean, nRemoveBone)(JNIEnv*, jclass, jlong layer, jint bone) { RLOCK; return g_rig.layer(layer)->removeBone(bone) ? JNI_TRUE : JNI_FALSE; }
RFN(jboolean, nSetKey)(JNIEnv*, jclass, jlong layer, jint bone, jint frame, jfloat rot, jfloat tx, jfloat ty) {
    RLOCK;
    return g_rig.layer(layer)->setKey(bone, frame, {rot, tx, ty}) ? JNI_TRUE : JNI_FALSE;
}
RFN(jboolean, nRemoveKey)(JNIEnv*, jclass, jlong layer, jint bone, jint frame) { RLOCK; return g_rig.layer(layer)->removeKey(bone, frame) ? JNI_TRUE : JNI_FALSE; }
RFN(jboolean, nSetMesh)(JNIEnv*, jclass, jlong layer, jint frame, jboolean on) { RLOCK; return g_rig.layer(layer)->setMesh(frame, on == JNI_TRUE) ? JNI_TRUE : JNI_FALSE; }
RFN(jboolean, nMarkDrawn)(JNIEnv*, jclass, jlong layer, jint frame, jboolean on) { RLOCK; return g_rig.layer(layer)->markDrawn(frame, on == JNI_TRUE) ? JNI_TRUE : JNI_FALSE; }
RFN(void, nSetCoverage)(JNIEnv*, jclass, jlong layer, jfloat c) { RLOCK; g_rig.layer(layer)->setCoverage(c); }
RFN(void, nSetOverride)(JNIEnv*, jclass, jlong layer, jint mode) { RLOCK; g_rig.layer(layer)->setOverride(mode); }
RFN(void, nEvent)(JNIEnv*, jclass, jlong layer, jint ev) {
    if (ev < 0 || ev > static_cast<int>(studio::rig::Event::FrameChanged)) return;
    RLOCK;
    g_rig.layer(layer)->onEvent(static_cast<studio::rig::Event>(ev));
}

/** [modo, modoAuto, manual, uso, temBones, parcial, desenhadoDepois, framesComPose, totalFrames, mudou, modoAnterior]. */
RFN(jfloatArray, nDetect)(JNIEnv* env, jclass, jlong layer) {
    studio::rig::Detection d;
    {
        RLOCK;
        d = g_rig.layer(layer)->detect();
    }
    return floats(env, {static_cast<float>(static_cast<int>(d.mode)), static_cast<float>(static_cast<int>(d.autoMode)), d.manual ? 1.f : 0.f,
                        d.usageRatio, d.hasBones ? 1.f : 0.f, d.partial ? 1.f : 0.f, d.drawnAfterBones ? 1.f : 0.f,
                        static_cast<float>(d.framesWithBones), static_cast<float>(d.totalFrames), d.changed ? 1.f : 0.f,
                        static_cast<float>(static_cast<int>(d.previous))});
}
/** Regiões rigadas, separadas por vírgula (UTF-8). */
RFN(jbyteArray, nRegions)(JNIEnv* env, jclass, jlong layer) {
    std::string s;
    {
        RLOCK;
        for (const auto& r : g_rig.layer(layer)->detect().regions) { if (!s.empty()) s += ','; s += r; }
    }
    return utf8Out(env, s);
}
RFN(jbyteArray, nToText)(JNIEnv* env, jclass, jlong layer) {
    std::string s;
    {
        RLOCK;
        s = g_rig.layer(layer)->toText();
    }
    return utf8Out(env, s);
}
RFN(jboolean, nFromText)(JNIEnv* env, jclass, jlong layer, jbyteArray text) {
    const std::string t = utf8(env, text);
    RLOCK;
    return g_rig.layer(layer)->fromText(t) ? JNI_TRUE : JNI_FALSE;
}
RFN(jint, nBadgeColor)(JNIEnv*, jclass, jint mode) {
    if (mode < 0 || mode > 2) mode = 0;
    return static_cast<jint>(studio::rig::badgeColor(static_cast<studio::rig::Mode>(mode)));
}
RFN(jboolean, nMicroAnimation)(JNIEnv*, jclass, jint from, jint to) {
    return studio::rig::wantsMicroAnimation(static_cast<studio::rig::Mode>(from), static_cast<studio::rig::Mode>(to)) ? JNI_TRUE : JNI_FALSE;
}
