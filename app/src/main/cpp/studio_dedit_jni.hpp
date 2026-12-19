// Ponte JNI do editor com histórico (objeto Kotlin com.animationstudio.data.NativeEdit; ver studio_dedit.hpp).
// Usa o mesmo handle do projeto (NativeDoc.nOpen). Cada operação muda o documento em memória, marca o que mudou para a próxima
// gravação (NativeDoc.nCommit) e avisa o compositor, que só repinta os desenhos tocados. Incluído em studio_guides_jni.cpp.
#pragma once
#include "studio_dfill.hpp"
#include "studio_doc_jni.hpp"

#define EFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_data_NativeEdit_##name

namespace {
/** Editor do projeto [h] (criado no primeiro pedido). Chamar com gDocMutex tomado. */
studio::dedit::Editor* editOf(jlong h) {
    studio::pstore::Project* p = docOf(h);
    if (!p) return nullptr;
    auto& e = gDocEdit[h];
    if (!e) {
        e = std::make_unique<studio::dedit::Editor>(p);
        e->onDrawingChanged = [h](int64_t id) {
            auto r = gDocRend.find(h);
            if (r != gDocRend.end()) r->second->drawingChanged(id);
        };
    }
    return e.get();
}
}  // namespace

/** [passos a desfazer, passos a refazer]. */
EFN(jlongArray, nHistory)(JNIEnv* env, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return docLongs(env, {e ? static_cast<jlong>(e->undoCount()) : 0, e ? static_cast<jlong>(e->redoCount()) : 0});
}
EFN(jboolean, nUndo)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && e->undo() ? JNI_TRUE : JNI_FALSE;
}
EFN(jboolean, nRedo)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && e->redo() ? JNI_TRUE : JNI_FALSE;
}
EFN(void, nBeginGroup)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::dedit::Editor* e = editOf(h)) e->beginGroup();
}
EFN(void, nEndGroup)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::dedit::Editor* e = editOf(h)) e->endGroup();
}
EFN(void, nClearHistory)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::dedit::Editor* e = editOf(h)) e->clearHistory();
}

/** Acrescenta um traço ao desenho (mesmos argumentos que NativeDoc.nAddStroke, mais o id do desenho). */
EFN(jboolean, nAddStroke)(JNIEnv* env, jclass, jlong h, jlong drawing, jint color, jfloat width, jfloat taper, jfloat hardness, jboolean erase,
                          jint mode, jstring brush, jfloatArray xy, jfloatArray pressure, jfloatArray time, jintArray fill, jbyteArray png,
                          jfloatArray img) {
    DocStrokeArgs a;
    docParseStroke(env, &a, color, width, taper, hardness, erase, mode, brush, xy, pressure, time, fill, png, img);
    if (!a.ok) return JNI_FALSE;
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    if (!e) return JNI_FALSE;
    studio::pstore::Project* p = docOf(h);
    studio::pdoc::Stroke s;
    p->makeStroke(a.in, &s);
    return e->addStroke(drawing, std::move(s)) ? JNI_TRUE : JNI_FALSE;
}
EFN(jboolean, nRemoveStrokes)(JNIEnv* env, jclass, jlong h, jlong drawing, jintArray idx) {
    std::vector<size_t> v;
    if (idx != nullptr) {
        const jsize n = env->GetArrayLength(idx);
        std::vector<jint> tmp(static_cast<size_t>(n));
        if (n > 0) env->GetIntArrayRegion(idx, 0, n, tmp.data());
        for (jint i : tmp) if (i >= 0) v.push_back(static_cast<size_t>(i));
    }
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && e->removeStrokes(drawing, std::move(v)) ? JNI_TRUE : JNI_FALSE;
}
EFN(jboolean, nClearDrawing)(JNIEnv*, jclass, jlong h, jlong drawing) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && e->clearDrawing(drawing) ? JNI_TRUE : JNI_FALSE;
}

// ---- frames de UMA camada ----
EFN(jlong, nInsertFrame)(JNIEnv*, jclass, jlong h, jint layer, jint at) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && layer >= 0 && at >= 0 ? e->insertFrame(static_cast<size_t>(layer), static_cast<size_t>(at)) : -1;
}
EFN(jlong, nDuplicateFrame)(JNIEnv*, jclass, jlong h, jint layer, jint at) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && layer >= 0 && at >= 0 ? e->duplicateFrame(static_cast<size_t>(layer), static_cast<size_t>(at)) : -1;
}
EFN(jboolean, nExposeFrame)(JNIEnv*, jclass, jlong h, jint layer, jint at) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && layer >= 0 && at >= 0 && e->exposeFrame(static_cast<size_t>(layer), static_cast<size_t>(at)) ? JNI_TRUE : JNI_FALSE;
}
EFN(jboolean, nRemoveFrame)(JNIEnv*, jclass, jlong h, jint layer, jint at) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && layer >= 0 && at >= 0 && e->removeFrame(static_cast<size_t>(layer), static_cast<size_t>(at)) ? JNI_TRUE : JNI_FALSE;
}
EFN(jboolean, nMoveFrame)(JNIEnv*, jclass, jlong h, jint layer, jint from, jint to) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && layer >= 0 && from >= 0 && to >= 0 &&
                   e->moveFrame(static_cast<size_t>(layer), static_cast<size_t>(from), static_cast<size_t>(to))
               ? JNI_TRUE : JNI_FALSE;
}

// ---- camadas ----
EFN(jlong, nAddLayer)(JNIEnv* env, jclass, jlong h, jint index, jstring name, jint kind) {
    const std::string nm = docUtf8(env, name);
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && index >= 0 ? e->addLayer(static_cast<size_t>(index), nm, kind) : -1;
}
EFN(jboolean, nRemoveLayer)(JNIEnv*, jclass, jlong h, jint index) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && index >= 0 && e->removeLayer(static_cast<size_t>(index)) ? JNI_TRUE : JNI_FALSE;
}
EFN(jboolean, nMoveLayer)(JNIEnv*, jclass, jlong h, jint from, jint to) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && from >= 0 && to >= 0 && e->moveLayer(static_cast<size_t>(from), static_cast<size_t>(to)) ? JNI_TRUE : JNI_FALSE;
}
/** [name] null = não muda; [opacity] e [tail] negativos = não mudam; [visible] -1 = não muda, 0 oculta, 1 mostra. */
EFN(jboolean, nSetLayerProps)(JNIEnv* env, jclass, jlong h, jint index, jstring name, jint opacity, jint visible, jint tail) {
    const bool hasName = name != nullptr;
    const std::string nm = hasName ? docUtf8(env, name) : std::string();
    const int32_t op = opacity, tl = tail;
    const bool vis = visible > 0;
    studio::dedit::Editor::Props pr;
    if (hasName) pr.name = &nm;
    if (opacity >= 0) pr.opacity = &op;
    if (visible >= 0) pr.visible = &vis;
    if (tail >= 0) pr.tail = &tl;
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && index >= 0 && e->setLayerProps(static_cast<size_t>(index), pr) ? JNI_TRUE : JNI_FALSE;
}
EFN(jboolean, nSetSceneLength)(JNIEnv*, jclass, jlong h, jint n) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    return e && e->setSceneLength(n) ? JNI_TRUE : JNI_FALSE;
}
/** O quadro atual não entra no histórico (é navegação, não edição). */
EFN(void, nSetCurrentFrame)(JNIEnv*, jclass, jlong h, jint frame) {
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::pstore::Project* p = docOf(h)) p->doc.currentFrame = frame < 0 ? 0 : frame;
}

// ---- balde de tinta (studio_dfill.hpp) ----
namespace {
studio::FillParams fillParams(jint inkAlpha, jint tolerance, jint gapCells) {
    studio::FillParams f;
    if (inkAlpha >= 0) f.inkAlpha = inkAlpha;
    if (tolerance >= 0) f.colorTolerance = tolerance;
    if (gapCells >= 0) f.userGapCells = gapCells;
    return f;
}
bool sheetOk(jint w, jint h) { return w >= 1 && h >= 1 && w <= 8192 && h <= 8192; }
}  // namespace

/** Um toque do balde em (sx, sy) sobre a folha de [w] x [hgt]. Parâmetros negativos = valores por defeito. */
EFN(jboolean, nBucket)(JNIEnv*, jclass, jlong h, jlong drawing, jint w, jint hgt, jint sx, jint sy, jint argb, jint inkAlpha, jint tolerance,
                       jint gapCells) {
    if (!sheetOk(w, hgt)) return JNI_FALSE;
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    studio::pstore::Project* p = docOf(h);
    return e && p && studio::dfill::bucket(*e, *p, drawing, w, hgt, sx, sy, static_cast<uint32_t>(argb), fillParams(inkAlpha, tolerance, gapCells))
               ? JNI_TRUE : JNI_FALSE;
}
/** Arrastar para preencher: devolve quantas regiões foram preenchidas (um só passo de desfazer). */
EFN(jint, nBucketDrag)(JNIEnv* env, jclass, jlong h, jlong drawing, jint w, jint hgt, jfloatArray xy, jint argb, jint inkAlpha, jint tolerance,
                       jint gapCells) {
    if (!sheetOk(w, hgt) || xy == nullptr) return 0;
    const jsize n2 = env->GetArrayLength(xy);
    std::vector<float> pts(static_cast<size_t>(n2));
    if (n2 > 0) env->GetFloatArrayRegion(xy, 0, n2, pts.data());
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::dedit::Editor* e = editOf(h);
    studio::pstore::Project* p = docOf(h);
    if (!e || !p) return 0;
    return studio::dfill::bucketDrag(*e, *p, drawing, w, hgt, pts.data(), static_cast<size_t>(n2 / 2), static_cast<uint32_t>(argb),
                                     fillParams(inkAlpha, tolerance, gapCells));
}
