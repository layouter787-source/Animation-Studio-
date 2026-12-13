// Ponte JNI da vista do canvas (objeto Kotlin NativeView): pirâmide de mips por camada e composição do ecrã a partir dos
// mesmos pixéis (studio_view.hpp). Incluído no fim de studio_guides_jni.cpp, depois de studio_canvas_jni.hpp (usa cvLayer()).
#pragma once
#include "studio_view.hpp"

#define VWFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeView_##name

namespace {
struct VwPyr {
    const studio::canvas::Layer* owner = nullptr;  // para detectar uma camada recriada com o mesmo handle
    std::unique_ptr<studio::canvas::Pyramid> pyr;
};
std::unordered_map<jlong, VwPyr> gVwPyr;  // protegido por gCvMutex

studio::canvas::Pyramid* vwPyramid(jlong layer, bool build) {
    CvLayer* l = cvLayer(layer);
    if (!l) { gVwPyr.erase(layer); return nullptr; }
    auto it = gVwPyr.find(layer);
    if (it != gVwPyr.end() && it->second.owner == &l->layer) return it->second.pyr.get();
    if (!build) return nullptr;
    VwPyr v;
    v.owner = &l->layer;
    v.pyr = std::make_unique<studio::canvas::Pyramid>(l->layer);
    return (gVwPyr[layer] = std::move(v)).pyr.get();
}
}  // namespace

/** Reconstrói os mips só no retângulo alterado da camada (cria a pirâmide na primeira chamada). */
VWFN(void, nRefresh)(JNIEnv*, jclass, jlong layer, jint x0, jint y0, jint x1, jint y1) {
    std::lock_guard<std::mutex> g(gCvMutex);
    studio::canvas::Pyramid* p = vwPyramid(layer, false);
    if (!p) { vwPyramid(layer, true); return; }
    p->refresh(studio::canvas::Rect{x0, y0, x1, y1});
}
VWFN(void, nDrop)(JNIEnv*, jclass, jlong layer) {
    std::lock_guard<std::mutex> g(gCvMutex);
    gVwPyr.erase(layer);
}
/** Compõe as camadas (de baixo para cima) para `out` (ARGB, w*h). view: escala, ox, oy. cores: 0xRRGGBB. Devolve o nível de mip usado (-1 se falhar). */
VWFN(jint, nCompose)(JNIEnv* env, jclass, jlongArray layers, jfloatArray opacity, jint bg, jint outside, jfloat scale, jfloat ox, jfloat oy, jint w, jint h, jintArray out) {
    if (!layers || !opacity || !out || w < 1 || h < 1) return -1;
    const jsize n = env->GetArrayLength(layers);
    if (n < 1 || env->GetArrayLength(opacity) < n || env->GetArrayLength(out) < w * h) return -1;
    std::vector<jlong> ids(n);
    std::vector<jfloat> op(n);
    env->GetLongArrayRegion(layers, 0, n, ids.data());
    env->GetFloatArrayRegion(opacity, 0, n, op.data());
    std::vector<const studio::canvas::Pyramid*> pyrs;
    std::vector<const studio::canvas::Layer*> srcs;
    std::vector<float> opv;
    std::vector<uint8_t> px;
    int lvl = -1;
    {
        std::lock_guard<std::mutex> g(gCvMutex);
        for (jsize i = 0; i < n; ++i) {
            studio::canvas::Pyramid* p = vwPyramid(ids[i], true);
            if (!p) continue;
            pyrs.push_back(p);
            srcs.push_back(&cvLayer(ids[i])->layer);
            opv.push_back(op[i]);
        }
        if (pyrs.empty()) return -1;
        const uint8_t bgc[3] = {static_cast<uint8_t>((bg >> 16) & 255), static_cast<uint8_t>((bg >> 8) & 255), static_cast<uint8_t>(bg & 255)};
        const uint8_t oc[3] = {static_cast<uint8_t>((outside >> 16) & 255), static_cast<uint8_t>((outside >> 8) & 255), static_cast<uint8_t>(outside & 255)};
        studio::canvas::View v;
        v.scale = scale; v.ox = ox; v.oy = oy; v.w = w; v.h = h;
        studio::canvas::composeView(pyrs, srcs, opv, bgc, oc, v, px);
        lvl = pyrs[0]->levelFor(scale);
    }
    std::vector<jint> argb(static_cast<size_t>(w) * h);
    for (size_t i = 0; i < argb.size(); ++i)
        argb[i] = static_cast<jint>(0xFF000000u | (static_cast<uint32_t>(px[i * 4]) << 16) | (static_cast<uint32_t>(px[i * 4 + 1]) << 8) | px[i * 4 + 2]);
    env->SetIntArrayRegion(out, 0, w * h, argb.data());
    return lvl;
}
