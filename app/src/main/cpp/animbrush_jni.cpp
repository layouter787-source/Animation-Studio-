#include <jni.h>

#include <cstring>
#include <string>
#include <vector>

#include <map>
#include <mutex>

#include "animbrush_core.h"
#include "studio_recolor.hpp"

namespace {
/** Vetor devolvido ao Kotlin: [largura, altura, bits(x), bits(y), bits(escala), píxeis ARGB...]. */
jintArray packImage(JNIEnv* env, const abridge::Image& img) {
    if (img.w <= 0 || img.h <= 0) return nullptr;
    const jsize n = static_cast<jsize>(5 + img.argb.size());
    jintArray out = env->NewIntArray(n);
    if (out == nullptr) return nullptr;
    int32_t head[5];
    head[0] = img.w;
    head[1] = img.h;
    std::memcpy(&head[2], &img.x, sizeof(float));
    std::memcpy(&head[3], &img.y, sizeof(float));
    std::memcpy(&head[4], &img.scale, sizeof(float));
    env->SetIntArrayRegion(out, 0, 5, reinterpret_cast<const jint*>(head));
    env->SetIntArrayRegion(out, 5, static_cast<jsize>(img.argb.size()), reinterpret_cast<const jint*>(img.argb.data()));
    return out;
}

// Cor própria: o pincel ignora a cor pedida (vela, fogo, luzes). Decidido uma vez por pincel com um traço de teste magenta.
std::mutex g_ownMu;
std::map<std::string, bool> g_own;

bool ownColor(const std::string& id) {
    {
        std::lock_guard<std::mutex> lk(g_ownMu);
        auto it = g_own.find(id);
        if (it != g_own.end()) return it->second;
    }
    const float pts[9] = {20, 20, 1, 60, 24, 1, 100, 20, 1};
    abridge::Image img;
    bool own = false;
    if (abridge::render(id.c_str(), pts, 3, 8.f, 1.f, 0.f, 1.f, 12345u, false, img) && !img.argb.empty()) {
        own = studio::recolor::isOwnColor(img.argb.data(), img.argb.size());
    }
    std::lock_guard<std::mutex> lk(g_ownMu);
    g_own[id] = own;
    return own;
}

// Traço ao vivo em curso: se o pincel é de cor própria, recolore cada área devolvida com a cor do utilizador.
bool g_liveRecolor = false;
float g_liveRgb[3] = {0, 0, 0};

void recolorImage(abridge::Image& img, const float rgb[3], float fixedMax = 0.f) {
    studio::recolor::recolorPixels(img.argb.data(), img.argb.size(), rgb, fixedMax);
}
}  // namespace

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_animationstudio_ui_AnimBrushNative_nativeAvailable(JNIEnv*, jobject) {
    return abridge::available() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_animationstudio_ui_AnimBrushNative_nativeInit(JNIEnv* env, jobject, jbyteArray pack) {
    if (pack == nullptr) return abridge::init(nullptr, 0) ? JNI_TRUE : JNI_FALSE;
    const jsize n = env->GetArrayLength(pack);
    std::vector<uint8_t> data(static_cast<size_t>(n));
    env->GetByteArrayRegion(pack, 0, n, reinterpret_cast<jbyte*>(data.data()));
    return abridge::init(data.data(), data.size()) ? JNI_TRUE : JNI_FALSE;
}

// Bytes UTF-8 (NewStringUTF só aceita "UTF-8 modificado"; assim não há problema com caracteres fora do BMP).
JNIEXPORT jbyteArray JNICALL Java_com_animationstudio_ui_AnimBrushNative_nativeCatalog(JNIEnv* env, jobject) {
    const std::string json = abridge::catalog();
    jbyteArray out = env->NewByteArray(static_cast<jsize>(json.size()));
    if (out != nullptr) env->SetByteArrayRegion(out, 0, static_cast<jsize>(json.size()), reinterpret_cast<const jbyte*>(json.data()));
    return out;
}

/** Devolve null (nada para desenhar ou pincel desconhecido) ou o vetor descrito em packImage. */
JNIEXPORT jintArray JNICALL Java_com_animationstudio_ui_AnimBrushNative_nativeRender(
    JNIEnv* env, jobject, jstring id, jfloatArray pts, jfloat radius, jfloat r, jfloat g, jfloat b, jint seed, jboolean eraser) {
    if (id == nullptr || pts == nullptr) return nullptr;
    const jsize total = env->GetArrayLength(pts);
    const int count = static_cast<int>(total / 3);
    if (count < 1) return nullptr;
    std::vector<float> p(static_cast<size_t>(count) * 3);
    env->GetFloatArrayRegion(pts, 0, count * 3, p.data());
    const char* cid = env->GetStringUTFChars(id, nullptr);
    if (cid == nullptr) return nullptr;
    abridge::Image img;
    const std::string sid(cid);
    const bool ok = abridge::render(cid, p.data(), count, radius, r, g, b, static_cast<uint32_t>(seed), eraser == JNI_TRUE, img);
    env->ReleaseStringUTFChars(id, cid);
    if (!ok) return nullptr;
    if (eraser != JNI_TRUE && ownColor(sid)) {
        const float rgb[3] = {r, g, b};
        recolorImage(img, rgb, 1.f);
    }
    return packImage(env, img);
}

// ---- traço ao vivo: devolvem a área alterada (como nativeRender) ou null se nada mudou ----

JNIEXPORT jintArray JNICALL Java_com_animationstudio_ui_AnimBrushNative_nativeLiveBegin(
    JNIEnv* env, jobject, jstring id, jfloat sheetW, jfloat sheetH, jfloat radius, jfloat r, jfloat g, jfloat b, jint seed,
    jboolean eraser, jfloat x, jfloat y, jfloat pressure) {
    if (id == nullptr) return nullptr;
    const char* cid = env->GetStringUTFChars(id, nullptr);
    if (cid == nullptr) return nullptr;
    abridge::Image img;
    const std::string sid(cid);
    const bool ok = abridge::liveBegin(cid, sheetW, sheetH, radius, r, g, b, static_cast<uint32_t>(seed), eraser == JNI_TRUE, x, y, pressure, img);
    env->ReleaseStringUTFChars(id, cid);
    if (!ok) return nullptr;
    g_liveRecolor = eraser != JNI_TRUE && ownColor(sid);
    g_liveRgb[0] = r; g_liveRgb[1] = g; g_liveRgb[2] = b;
    if (g_liveRecolor) recolorImage(img, g_liveRgb, 1.f);
    return packImage(env, img);
}

JNIEXPORT jintArray JNICALL Java_com_animationstudio_ui_AnimBrushNative_nativeLiveMove(
    JNIEnv* env, jobject, jfloat x, jfloat y, jfloat pressure, jfloat dtSeconds) {
    abridge::Image img;
    if (!abridge::liveMove(x, y, pressure, dtSeconds, img)) return nullptr;
    if (g_liveRecolor) recolorImage(img, g_liveRgb, 1.f);
    return packImage(env, img);
}

JNIEXPORT jintArray JNICALL Java_com_animationstudio_ui_AnimBrushNative_nativeLiveEnd(JNIEnv* env, jobject) {
    abridge::Image img;
    if (!abridge::liveEnd(img)) return nullptr;
    if (g_liveRecolor) recolorImage(img, g_liveRgb, 1.f);
    g_liveRecolor = false;
    return packImage(env, img);
}

JNIEXPORT void JNICALL Java_com_animationstudio_ui_AnimBrushNative_nativeLiveCancel(JNIEnv*, jobject) {
    abridge::liveCancel();
}

}  // extern "C"
