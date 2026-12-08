// Ponte JNI do motor híbrido (objeto Kotlin NativeRig). Incluído no fim de studio_guides_jni.cpp (usa floats()).
#pragma once
#include <string>

#include "studio_rig.hpp"
#include "studio_skin.hpp"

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

/** Cria um bone arrastando de (x0,y0) a (x1,y1); com pai nasce na ponta dele. Devolve o id ou -1. */
RFN(jint, nAddBoneWorld)(JNIEnv* env, jclass, jlong layer, jint parent, jbyteArray name, jbyteArray region, jfloat x0, jfloat y0, jfloat x1, jfloat y1, jboolean parentAtTip) {
    const std::string n = utf8(env, name), r = utf8(env, region);
    RLOCK;
    return g_rig.layer(layer)->addBoneWorld(parent, n, r, x0, y0, x1, y1, parentAtTip == JNI_TRUE);
}
/** Pose no frame: [id, x0, y0, x1, y1] por bone. */
/** Bind pose (repouso), no mesmo formato de nPose. */
RFN(jfloatArray, nPoseRest)(JNIEnv* env, jclass, jlong layer, jint frame) {
    std::vector<float> o;
    {
        RLOCK;
        for (const auto& w : g_rig.layer(layer)->pose(frame, false)) {
            o.push_back(static_cast<float>(w.id)); o.push_back(w.x0); o.push_back(w.y0); o.push_back(w.x1); o.push_back(w.y1);
        }
    }
    return floats(env, o);
}
RFN(jfloatArray, nPose)(JNIEnv* env, jclass, jlong layer, jint frame) {
    std::vector<float> o;
    {
        RLOCK;
        for (const auto& w : g_rig.layer(layer)->pose(frame, frame >= 0)) { o.push_back(static_cast<float>(w.id)); o.push_back(w.x0); o.push_back(w.y0); o.push_back(w.x1); o.push_back(w.y1); }
    }
    return floats(env, o);
}
RFN(jboolean, nPoseDrag)(JNIEnv*, jclass, jlong layer, jint bone, jint frame, jfloat x, jfloat y) {
    RLOCK;
    return g_rig.layer(layer)->poseDrag(bone, frame, x, y) ? JNI_TRUE : JNI_FALSE;
}
/** [id, parte] do bone sob (x,y): parte 1 = ponta, 0 = corpo; id -1 = nenhum. */
RFN(jintArray, nHit)(JNIEnv* env, jclass, jlong layer, jint frame, jfloat x, jfloat y, jfloat tol) {
    std::pair<int, int> h;
    {
        RLOCK;
        h = g_rig.layer(layer)->hit(frame, x, y, tol);
    }
    jint v[2] = {h.first, h.second};
    jintArray r = env->NewIntArray(2);
    env->SetIntArrayRegion(r, 0, 2, v);
    return r;
}
RFN(jboolean, nHasKey)(JNIEnv*, jclass, jlong layer, jint bone, jint frame) { RLOCK; return g_rig.layer(layer)->hasKey(bone, frame) ? JNI_TRUE : JNI_FALSE; }

/** Ferramentas avançadas do rig: pesos, limites, IK e organização hierárquica. */
RFN(jboolean, nSetLimits)(JNIEnv*, jclass, jlong layer, jint bone, jfloat lo, jfloat hi) {
    RLOCK; return g_rig.layer(layer)->setLimits(bone,lo,hi) ? JNI_TRUE : JNI_FALSE;
}
RFN(jboolean, nSetInfluenceRadius)(JNIEnv*, jclass, jlong layer, jint bone, jfloat radius) {
    RLOCK; return g_rig.layer(layer)->setInfluenceRadius(bone,radius) ? JNI_TRUE : JNI_FALSE;
}
RFN(jboolean, nPaintWeight)(JNIEnv*, jclass, jlong layer, jint bone, jfloat x, jfloat y, jfloat radius, jfloat value) {
    RLOCK; return g_rig.layer(layer)->paintWeight(bone,x,y,radius,value) ? JNI_TRUE : JNI_FALSE;
}
RFN(void, nClearWeights)(JNIEnv*, jclass, jlong layer, jint bone) { RLOCK; g_rig.layer(layer)->clearWeights(bone); }
RFN(jboolean, nSetParent)(JNIEnv*, jclass, jlong layer, jint bone, jint parent, jboolean parentAtTip) {
    RLOCK; return g_rig.layer(layer)->setParent(bone,parent,parentAtTip == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
RFN(jboolean, nMoveBone)(JNIEnv*, jclass, jlong layer, jint bone, jint direction) {
    RLOCK; return g_rig.layer(layer)->moveBone(bone,direction) ? JNI_TRUE : JNI_FALSE;
}
RFN(jboolean, nSolveIK)(JNIEnv*, jclass, jlong layer, jint endBone, jint frame, jfloat x, jfloat y, jint bendSign) {
    RLOCK; return g_rig.layer(layer)->solveTwoBoneIK(endBone,frame,x,y,bendSign) ? JNI_TRUE : JNI_FALSE;
}
RFN(jintArray, nBoneTree)(JNIEnv* env, jclass, jlong layer) {
    std::vector<jint> out;
    { RLOCK; for(const auto& b:g_rig.layer(layer)->bones()){out.push_back(b.id);out.push_back(b.parent);out.push_back(b.parentAtTip ? 1 : 0);} }
    jintArray a=env->NewIntArray(static_cast<jsize>(out.size()));
    if(a && !out.empty())env->SetIntArrayRegion(a,0,static_cast<jsize>(out.size()),out.data());
    return a;
}

/** Define os IDs persistentes dos traços do elemento associado a este rig. */
RFN(jboolean, nSetTargetStrokes)(JNIEnv* env, jclass, jlong layer, jlongArray idsArray) {
    if (idsArray == nullptr) return JNI_FALSE;
    const jsize n = env->GetArrayLength(idsArray);
    if (n < 0 || n > 200000) return JNI_FALSE;
    std::vector<jlong> raw(static_cast<size_t>(n));
    if (n > 0) env->GetLongArrayRegion(idsArray, 0, n, raw.data());
    std::vector<int64_t> ids(raw.begin(), raw.end());
    RLOCK;
    return g_rig.layer(layer)->setTargetStrokeIds(ids) ? JNI_TRUE : JNI_FALSE;
}
RFN(jlongArray, nTargetStrokes)(JNIEnv* env, jclass, jlong layer) {
    std::vector<jlong> ids;
    {
        RLOCK;
        const auto* l = g_rig.layer(layer, false);
        if (l != nullptr) for (int64_t id : l->targetStrokeIds()) ids.push_back(static_cast<jlong>(id));
    }
    jlongArray out = env->NewLongArray(static_cast<jsize>(ids.size()));
    if (out && !ids.empty()) env->SetLongArrayRegion(out, 0, static_cast<jsize>(ids.size()), ids.data());
    return out;
}

RFN(jboolean, nHasExplicitTarget)(JNIEnv*, jclass, jlong layer) {
    RLOCK;
    const auto* l = g_rig.layer(layer, false);
    return l != nullptr && l->hasExplicitTarget() ? JNI_TRUE : JNI_FALSE;
}

/** Deforma uma lista plana de pontos x,y usando pesos, bind pose e pose atual do rig. */
RFN(jfloatArray, nDeformPoints)(JNIEnv* env, jclass, jlong layer, jint frame, jfloatArray xy) {
    if (xy == nullptr) return nullptr;
    const jsize count=env->GetArrayLength(xy);
    if (count<=0 || (count&1)!=0 || count>4000000) return nullptr;
    std::vector<jfloat> src(static_cast<size_t>(count));
    env->GetFloatArrayRegion(xy,0,count,src.data());
    std::vector<studio::rig::World> rp,cp;
    std::vector<studio::rig::Bone> bones;
    std::vector<studio::rig::WeightStamp> weights;
    {
        RLOCK;
        auto* l=g_rig.layer(layer,false);
        if(!l || !l->hasBones()) return nullptr;
        rp=l->pose(frame,false); cp=l->pose(frame, frame >= 0); bones=l->bones(); weights=l->weightStamps();
    }
    std::vector<studio::mesh::P> points;
    points.reserve(static_cast<size_t>(count/2));
    for(jsize i=0;i<count;i+=2) points.push_back({src[static_cast<size_t>(i)],src[static_cast<size_t>(i+1)]});
    std::vector<studio::mesh::P> out;
    if(!studio::skin::pose(points,rp,cp,bones,weights,out)) return nullptr;
    std::vector<jfloat> flat; flat.reserve(static_cast<size_t>(count));
    for(const auto& p:out){flat.push_back(p.x);flat.push_back(p.y);}
    return floats(env,flat);
}

// ---- edição avançada de pose (cadeias IK, curvas, copiar/limpar pose, propriedades dos ossos) ----
RFN(jboolean, nSolveChainIK)(JNIEnv*, jclass, jlong layer, jint endBone, jint chain, jint frame, jfloat x, jfloat y, jint bendSign) {
    RLOCK; return g_rig.layer(layer)->solveChainIK(endBone, chain, frame, x, y, bendSign) ? JNI_TRUE : JNI_FALSE;
}
RFN(jint, nResetPose)(JNIEnv*, jclass, jlong layer, jint frame) { RLOCK; return g_rig.layer(layer)->resetPose(frame); }
RFN(jint, nKeyAll)(JNIEnv*, jclass, jlong layer, jint frame) { RLOCK; return g_rig.layer(layer)->keyAll(frame); }
RFN(jint, nCopyPose)(JNIEnv*, jclass, jlong layer, jint src, jint dst) { RLOCK; return g_rig.layer(layer)->copyPose(src, dst); }
RFN(jboolean, nSetEase)(JNIEnv*, jclass, jlong layer, jint bone, jint frame, jint ease) {
    RLOCK; return g_rig.layer(layer)->setEase(bone, frame, ease) ? JNI_TRUE : JNI_FALSE;
}
RFN(jboolean, nSetStretch)(JNIEnv*, jclass, jlong layer, jint bone, jint frame, jfloat sc) { RLOCK; return g_rig.layer(layer)->setStretch(bone, frame, sc) ? JNI_TRUE : JNI_FALSE; }
RFN(jboolean, nPoseStretch)(JNIEnv*, jclass, jlong layer, jint bone, jint frame, jfloat x, jfloat y) { RLOCK; return g_rig.layer(layer)->poseStretch(bone, frame, x, y) ? JNI_TRUE : JNI_FALSE; }
RFN(jfloat, nStretchAt)(JNIEnv*, jclass, jlong layer, jint bone, jint frame) { RLOCK; return g_rig.layer(layer)->stretchAt(bone, frame); }
RFN(jint, nEaseAt)(JNIEnv*, jclass, jlong layer, jint bone, jint frame) { RLOCK; return g_rig.layer(layer)->easeAt(bone, frame); }
RFN(jintArray, nKeyFrames)(JNIEnv* env, jclass, jlong layer, jint bone) {
    std::vector<jint> out;
    { RLOCK; for (int f : g_rig.layer(layer)->keyFrames(bone)) out.push_back(f); }
    jintArray a = env->NewIntArray(static_cast<jsize>(out.size()));
    if (a && !out.empty()) env->SetIntArrayRegion(a, 0, static_cast<jsize>(out.size()), out.data());
    return a;
}
RFN(jboolean, nRenameBone)(JNIEnv* env, jclass, jlong layer, jint bone, jbyteArray name) {
    const std::string n = utf8(env, name);
    RLOCK; return g_rig.layer(layer)->renameBone(bone, n) ? JNI_TRUE : JNI_FALSE;
}
/** Propriedades dos ossos, 8 floats por osso: id, pai, ligado à ponta (1/0), comprimento, rotação mínima, máxima, raio de influência, rotação de repouso. */
RFN(jfloatArray, nBoneProps)(JNIEnv* env, jclass, jlong layer) {
    std::vector<float> o;
    {
        RLOCK;
        for (const auto& b : g_rig.layer(layer)->bones()) {
            o.push_back(static_cast<float>(b.id)); o.push_back(static_cast<float>(b.parent)); o.push_back(b.parentAtTip ? 1.f : 0.f);
            o.push_back(b.len); o.push_back(b.minRot); o.push_back(b.maxRot); o.push_back(b.influenceRadius); o.push_back(b.rot);
        }
    }
    return floats(env, o);
}
/** Nomes dos ossos, um por linha, na mesma ordem de nBoneProps. */
RFN(jbyteArray, nBoneNames)(JNIEnv* env, jclass, jlong layer) {
    std::string s;
    {
        RLOCK;
        bool first = true;
        for (const auto& b : g_rig.layer(layer)->bones()) {
            if (!first) s += '\n';
            first = false;
            for (char c : b.name) s += (c == '\n' || c == '\r') ? ' ' : c;
        }
    }
    return utf8Out(env, s);
}
/** Marcas de peso pintadas de um osso (x, y, raio, valor por marca), para a sobreposição de pesos. */
RFN(jfloatArray, nWeightStamps)(JNIEnv* env, jclass, jlong layer, jint bone) {
    std::vector<float> o;
    {
        RLOCK;
        for (const auto& w : g_rig.layer(layer)->weightStamps()) {
            if (w.bone != bone) continue;
            o.push_back(w.x); o.push_back(w.y); o.push_back(w.radius); o.push_back(w.value);
        }
    }
    return floats(env, o);
}
/** Frame de bind do rig vivo (índice; -1 = nenhum) e natureza de cada frame (0 bind/sem rig, 1 guiado pelos ossos, 2 desenhado à mão). */
RFN(void, nSetBind)(JNIEnv*, jclass, jlong layer, jint frame) { RLOCK; g_rig.layer(layer)->setBindFrame(frame); }
RFN(jbyteArray, nFrameKinds)(JNIEnv* env, jclass, jlong layer) {
    std::vector<uint8_t> k;
    { RLOCK; k = g_rig.layer(layer)->frameKinds(); }
    jbyteArray a = env->NewByteArray(static_cast<jsize>(k.size()));
    if (a && !k.empty()) env->SetByteArrayRegion(a, 0, static_cast<jsize>(k.size()), reinterpret_cast<const jbyte*>(k.data()));
    return a;
}
