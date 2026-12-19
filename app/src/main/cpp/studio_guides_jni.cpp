// Ponte JNI das réguas (objeto Kotlin NativeGuides). A geometria está em studio_guides.hpp.
#include <jni.h>

#include <vector>

#include "studio_guides.hpp"
#include "studio_nib.hpp"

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

// ---- toques de lápis/carvão/pincéis suaves com pontas naturais (objeto Kotlin NativeNib; ver studio_nib.hpp) ----
#define NFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeNib_##name

/**
 * xy, pr, tm: n pontos (posição, pressão, ms desde o início). params (14): largura, espaçamento, jitter, tamanho da ponta,
 * opacidade da ponta, ponta início, ponta fim, ms da ponta, comprimento mínimo da ponta, máximo, velocidade-tamanho,
 * velocidade-opacidade, escala, semente.
 */
NFN(jfloatArray, nGenNib)(JNIEnv* env, jclass, jfloatArray xy, jfloatArray pr, jfloatArray tm, jint n, jfloatArray params) {
    if (xy == nullptr || n <= 0 || env->GetArrayLength(xy) < n * 2 || params == nullptr || env->GetArrayLength(params) < 14) return floats(env, {});
    std::vector<jfloat> a(static_cast<size_t>(n) * 2), p(static_cast<size_t>(n), 1.f), t(static_cast<size_t>(n), 0.f);
    env->GetFloatArrayRegion(xy, 0, n * 2, a.data());
    if (pr != nullptr && env->GetArrayLength(pr) >= n) env->GetFloatArrayRegion(pr, 0, n, p.data());
    if (tm != nullptr && env->GetArrayLength(tm) >= n) env->GetFloatArrayRegion(tm, 0, n, t.data());
    jfloat q[14];
    env->GetFloatArrayRegion(params, 0, 14, q);
    studio::nib::Params P;
    P.width = q[0]; P.spacing = q[1]; P.jitter = q[2]; P.minSize = q[3]; P.minAlpha = q[4]; P.startTip = q[5]; P.endTip = q[6];
    P.tipMs = q[7]; P.minTipW = q[8]; P.maxTipW = q[9]; P.speedSize = q[10]; P.speedAlpha = q[11]; P.scale = q[12]; P.seed = static_cast<int32_t>(q[13]);
    std::vector<studio::nib::S> in(static_cast<size_t>(n));
    for (jint i = 0; i < n; ++i) in[static_cast<size_t>(i)] = {a[2 * i], a[2 * i + 1], p[i], t[i]};
    return floats(env, studio::nib::dabs(in, P));
}

// ---- câmera completa (objeto Kotlin NativeCamera; ver studio_camera.hpp) ----
#include "studio_camera_jni.hpp"

// ---- seleção por máscara (objeto Kotlin NativeSelect; ver studio_select.hpp) ----
#include "studio_select_jni.hpp"

// ---- geometria do editor (objeto Kotlin NativeEdit; ver studio_edit.hpp) ----
#include "studio_edit_jni.hpp"

// ---- traço: suavização (objeto Kotlin NativeStroke; ver studio_smooth.hpp) ----
#include "studio_stroke_jni.hpp"

// ---- motor do canvas (objeto Kotlin NativeCanvas; ver studio_canvas.hpp e studio_session.hpp) ----
#include "studio_canvas_jni.hpp"

// ---- vista do canvas: mips + composição (objeto Kotlin NativeView; ver studio_view.hpp) ----
#include "studio_view_jni.hpp"

// ---- carimbos procedurais (objeto Kotlin NativeStamps; ver studio_stamps.hpp) ----
#include "studio_stamps_jni.hpp"

// ---- motor híbrido Traditional/Rigged/Hybrid (objeto Kotlin NativeRig; ver studio_rig.hpp) ----
#include "studio_rig_jni.hpp"

// ---- ferramenta Mesh: Draw / Generate / Smudge / Cut (objeto Kotlin NativeMesh; ver studio_mesh.hpp) ----
#include "studio_mesh_jni.hpp"

// ---- projeto em disco: diário binário + documento (objeto Kotlin NativeDoc; ver studio_pstore.hpp) ----
#include "studio_doc_jni.hpp"
#include "studio_dedit_jni.hpp"
#include "studio_gesture_jni.hpp"
