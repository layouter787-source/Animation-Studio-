// Ponte JNI do motor do canvas (objeto Kotlin NativeCanvas): camadas em tiles + sessão de traço + desfazer, tudo no C++.
// O Kotlin guarda só os "handles" (Long) e pede os píxeis do retângulo alterado para os mostrar. Incluído no fim de
// studio_guides_jni.cpp (usa floats()).
#pragma once
#include <memory>
#include <mutex>
#include <unordered_map>

#include "studio_session.hpp"
#include "studio_stroke.hpp"

#define CVFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeCanvas_##name

namespace {
struct CvLayer {
    studio::canvas::Layer layer;
    std::vector<studio::canvas::Layer::UndoStep> undo, redo;
    CvLayer(int w, int h) : layer(w, h) {}
};
struct CvSession {
    studio::session::Session s;
    CvLayer* target = nullptr;
};
std::mutex gCvMutex;
std::unordered_map<jlong, std::unique_ptr<CvLayer>> gCvLayers;
std::unordered_map<jlong, std::unique_ptr<CvSession>> gCvSessions;
jlong gCvNext = 1;

CvLayer* cvLayer(jlong h) { auto it = gCvLayers.find(h); return it == gCvLayers.end() ? nullptr : it->second.get(); }
CvSession* cvSession(jlong h) { auto it = gCvSessions.find(h); return it == gCvSessions.end() ? nullptr : it->second.get(); }

jintArray cvRect(JNIEnv* env, const studio::canvas::Rect& r) {
    jint v[4] = {r.x0, r.y0, r.x1, r.y1};
    jintArray out = env->NewIntArray(4);
    env->SetIntArrayRegion(out, 0, 4, v);
    return out;
}
/** params (20): largura, dureza, fluxo, espaçamento, corda, r, g, b, apagar, minSize, minAlpha, ponta início, ponta fim, ms da ponta,
 *  comprimento mín., máx., velocidade-tamanho, velocidade-opacidade, jitter, semente. */
bool cvBrush(JNIEnv* env, jfloatArray a, studio::session::Brush* b) {
    if (a == nullptr || env->GetArrayLength(a) < 20) return false;
    jfloat p[20];
    env->GetFloatArrayRegion(a, 0, 20, p);
    b->width = p[0]; b->hardness = p[1]; b->flow = p[2]; b->spacing = p[3]; b->rope = p[4];
    for (int i = 0; i < 3; ++i) b->rgb[i] = static_cast<uint8_t>(std::min(255.f, std::max(0.f, p[5 + i])));
    b->erase = p[8] > 0.5f;
    b->nib.minSize = p[9]; b->nib.minAlpha = p[10]; b->nib.startTip = p[11]; b->nib.endTip = p[12]; b->nib.tipMs = p[13];
    b->nib.minTipW = p[14]; b->nib.maxTipW = p[15]; b->nib.speedSize = p[16]; b->nib.speedAlpha = p[17]; b->nib.jitter = p[18];
    b->nib.seed = static_cast<int32_t>(p[19]);
    return true;
}
}  // namespace

CVFN(jlong, nLayerCreate)(JNIEnv*, jclass, jint w, jint h) {
    if (w < 1 || h < 1 || static_cast<long long>(w) * h > 100000000LL) return 0;
    std::lock_guard<std::mutex> g(gCvMutex);
    const jlong id = gCvNext++;
    gCvLayers[id] = std::make_unique<CvLayer>(w, h);
    return id;
}
CVFN(void, nLayerDestroy)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gCvMutex);
    gCvLayers.erase(h);
}
CVFN(jlong, nSessionCreate)(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> g(gCvMutex);
    const jlong id = gCvNext++;
    gCvSessions[id] = std::make_unique<CvSession>();
    return id;
}
CVFN(void, nSessionDestroy)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gCvMutex);
    gCvSessions.erase(h);
}
/** view: escala, rotação (rad), tx, ty. Devolve o retângulo alterado (x0,y0,x1,y1). */
CVFN(jintArray, nStrokeBegin)(JNIEnv* env, jclass, jlong sess, jlong layer, jfloatArray view, jfloatArray brush, jfloat x, jfloat y, jfloat p, jfloat tms) {
    std::lock_guard<std::mutex> g(gCvMutex);
    CvSession* s = cvSession(sess);
    CvLayer* l = cvLayer(layer);
    studio::session::Brush b;
    if (!s || !l || !cvBrush(env, brush, &b) || view == nullptr || env->GetArrayLength(view) < 4) return cvRect(env, {});
    jfloat v[4];
    env->GetFloatArrayRegion(view, 0, 4, v);
    studio::session::View vw;
    vw.scale = v[0] > 1e-6f ? v[0] : 1.f; vw.rot = v[1]; vw.tx = v[2]; vw.ty = v[3];
    s->target = l;
    return cvRect(env, s->s.begin(&l->layer, vw, b, x, y, p, tms));
}
CVFN(jintArray, nStrokeMove)(JNIEnv* env, jclass, jlong sess, jfloat x, jfloat y, jfloat p, jfloat tms) {
    std::lock_guard<std::mutex> g(gCvMutex);
    CvSession* s = cvSession(sess);
    if (!s || !s->target) return cvRect(env, {});
    return cvRect(env, s->s.move(x, y, p, tms));
}
/** Levanta: guarda o passo do desfazer na camada (e apaga o "refazer"). */
CVFN(jintArray, nStrokeEnd)(JNIEnv* env, jclass, jlong sess, jfloat x, jfloat y, jfloat p) {
    std::lock_guard<std::mutex> g(gCvMutex);
    CvSession* s = cvSession(sess);
    if (!s || !s->target) return cvRect(env, {});
    studio::canvas::Layer::UndoStep u;
    const studio::canvas::Rect r = s->s.end(x, y, p, &u);
    s->target->undo.push_back(std::move(u));
    s->target->redo.clear();
    if (s->target->undo.size() > 100) s->target->undo.erase(s->target->undo.begin());
    s->target = nullptr;
    return cvRect(env, r);
}
CVFN(jintArray, nUndo)(JNIEnv* env, jclass, jlong layer) {
    std::lock_guard<std::mutex> g(gCvMutex);
    CvLayer* l = cvLayer(layer);
    if (!l || l->undo.empty()) return cvRect(env, {});
    l->layer.clearDirty();
    studio::canvas::Layer::UndoStep inv = l->layer.apply(std::move(l->undo.back()));
    l->undo.pop_back();
    l->redo.push_back(std::move(inv));
    return cvRect(env, l->layer.dirty());
}
CVFN(jintArray, nRedo)(JNIEnv* env, jclass, jlong layer) {
    std::lock_guard<std::mutex> g(gCvMutex);
    CvLayer* l = cvLayer(layer);
    if (!l || l->redo.empty()) return cvRect(env, {});
    l->layer.clearDirty();
    studio::canvas::Layer::UndoStep inv = l->layer.apply(std::move(l->redo.back()));
    l->redo.pop_back();
    l->undo.push_back(std::move(inv));
    return cvRect(env, l->layer.dirty());
}
/** Copia o retângulo [x0,x1)x[y0,y1) da camada para `out` (ARGB não premultiplicado, linhas de largura x1-x0). */
CVFN(void, nCopyRect)(JNIEnv* env, jclass, jlong layer, jint x0, jint y0, jint x1, jint y1, jintArray out) {
    std::lock_guard<std::mutex> g(gCvMutex);
    CvLayer* l = cvLayer(layer);
    const int w = x1 - x0, h = y1 - y0;
    if (!l || out == nullptr || w < 1 || h < 1 || env->GetArrayLength(out) < w * h) return;
    std::vector<jint> px(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t p[4];
            l->layer.pixel(x0 + x, y0 + y, p);
            int r = p[0], gg = p[1], b = p[2];
            if (p[3] > 0 && p[3] < 255) { r = std::min(255, r * 255 / p[3]); gg = std::min(255, gg * 255 / p[3]); b = std::min(255, b * 255 / p[3]); }
            px[static_cast<size_t>(y) * w + x] = static_cast<jint>((static_cast<uint32_t>(p[3]) << 24) | (r << 16) | (gg << 8) | b);
        }
    env->SetIntArrayRegion(out, 0, w * h, px.data());
}
CVFN(jint, nTileCount)(JNIEnv*, jclass, jlong layer) {
    std::lock_guard<std::mutex> g(gCvMutex);
    CvLayer* l = cvLayer(layer);
    return l ? static_cast<jint>(l->layer.tileCount()) : -1;
}
/** Pinta na camada um traço já gravado (motor studio_stroke.hpp: tinta, pincéis de toques, lápis, linhas, grão, modos, borracha).
 *  spec (25): tipo, r, g, b, opacidade, apagar, modo, largura, dureza, ponta, ponta final (<0 = igual), espaçamento, fluxo, ponta dos toques,
 *  cerdas, variante, espaçamento do lápis, esbatimento, jitter do lápis, semente, linhas, jitter das linhas, grão, tipo de grão, alargamento da borracha.
 *  pts: n x (x, y, pressão, ms). undo != 0 guarda o passo no desfazer da camada. Devolve o retângulo alterado. */
CVFN(jintArray, nRenderStroke)(JNIEnv* env, jclass, jlong layer, jfloatArray spec, jfloatArray pts, jint n, jboolean undo) {
    if (spec == nullptr || pts == nullptr || n < 1 || env->GetArrayLength(spec) < 25 || env->GetArrayLength(pts) < n * 4) return cvRect(env, {});
    jfloat q[25];
    env->GetFloatArrayRegion(spec, 0, 25, q);
    std::vector<jfloat> raw(static_cast<size_t>(n) * 4);
    env->GetFloatArrayRegion(pts, 0, n * 4, raw.data());
    studio::stroke::Spec S;
    auto clamp01 = [](float v) { return std::min(1.f, std::max(0.f, v)); };
    S.kind = std::min(5, std::max(0, static_cast<int>(q[0])));
    for (int i = 0; i < 3; ++i) S.rgb[i] = static_cast<uint8_t>(std::min(255.f, std::max(0.f, q[1 + i])));
    S.alpha = clamp01(q[4]); S.erase = q[5] > 0.5f; S.mode = std::min(2, std::max(0, static_cast<int>(q[6])));
    S.width = std::max(0.f, q[7]); S.hardness = clamp01(q[8]); S.taper = std::max(0.f, q[9]); S.endTaper = q[10];
    S.spacing = std::max(0.01f, q[11]); S.flow = clamp01(q[12]); S.dabTaper = q[13]; S.bristle = q[14]; S.variant = static_cast<int>(q[15]);
    S.penSpacing = std::max(0.01f, q[16]); S.penFade = q[17]; S.penJitter = q[18]; S.seed = static_cast<int>(q[19]);
    S.lines = std::min(16, std::max(1, static_cast<int>(q[20]))); S.lineJitter = clamp01(q[21]);
    S.grain = clamp01(q[22]); S.grainKind = std::min(9, std::max(0, static_cast<int>(q[23]))); S.eraserBleed = std::max(0.f, q[24]);
    std::vector<studio::stroke::Pt> P(static_cast<size_t>(n));
    for (jint i = 0; i < n; ++i) P[i] = {raw[i * 4], raw[i * 4 + 1], raw[i * 4 + 2], raw[i * 4 + 3]};
    std::lock_guard<std::mutex> g(gCvMutex);
    CvLayer* l = cvLayer(layer);
    if (!l) return cvRect(env, {});
    l->layer.beginStroke();
    const studio::canvas::Rect r = studio::stroke::render(l->layer, S, P);
    studio::canvas::Layer::UndoStep u = l->layer.endStroke();
    if (undo) {
        l->undo.push_back(std::move(u));
        l->redo.clear();
        if (l->undo.size() > 100) l->undo.erase(l->undo.begin());
    }
    return cvRect(env, r);
}
