// Ponte JNI dos gestos de vários dedos (objeto Kotlin com.animationstudio.data.NativeGesture; ver studio_gesture.hpp).
// Cada função devolve uma máscara: 1 = desfazer, 2 = refazer, 4 = cancelar o traço em curso. Incluído em studio_guides_jni.cpp.
#pragma once
#include <memory>
#include <mutex>
#include <unordered_map>

#include "studio_gesture.hpp"

#define GFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_data_NativeGesture_##name

namespace {
std::mutex gGestureMutex;
std::unordered_map<jlong, std::unique_ptr<studio::gesture::Recognizer>> gGestures;
jlong gGestureNext = 1;

jint gestureMask(const studio::gesture::Result& r) { return static_cast<jint>(r.action) | (r.cancelStroke ? 4 : 0); }
}  // namespace

/** Cria um reconhecedor. [slop] = quanto um dedo pode andar sem deixar de ser toque (píxeis do ecrã). */
GFN(jlong, nCreate)(JNIEnv*, jclass, jfloat slop) {
    std::lock_guard<std::mutex> g(gGestureMutex);
    studio::gesture::Config c;
    if (slop > 1.f) c.slop = slop;
    const jlong h = gGestureNext++;
    gGestures[h] = std::make_unique<studio::gesture::Recognizer>(c);
    return h;
}
GFN(void, nDestroy)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gGestureMutex);
    gGestures.erase(h);
}
GFN(jint, nDown)(JNIEnv*, jclass, jlong h, jint id, jfloat x, jfloat y, jlong t) {
    std::lock_guard<std::mutex> g(gGestureMutex);
    auto it = gGestures.find(h);
    return it == gGestures.end() ? 0 : gestureMask(it->second->down(id, x, y, t));
}
GFN(jint, nMove)(JNIEnv*, jclass, jlong h, jint id, jfloat x, jfloat y, jlong t) {
    std::lock_guard<std::mutex> g(gGestureMutex);
    auto it = gGestures.find(h);
    return it == gGestures.end() ? 0 : gestureMask(it->second->move(id, x, y, t));
}
GFN(jint, nUp)(JNIEnv*, jclass, jlong h, jint id, jlong t) {
    std::lock_guard<std::mutex> g(gGestureMutex);
    auto it = gGestures.find(h);
    return it == gGestures.end() ? 0 : gestureMask(it->second->up(id, t));
}
GFN(jint, nTick)(JNIEnv*, jclass, jlong h, jlong t) {
    std::lock_guard<std::mutex> g(gGestureMutex);
    auto it = gGestures.find(h);
    return it == gGestures.end() ? 0 : gestureMask(it->second->tick(t));
}
/** true se há dois ou mais dedos pousados que ainda podem vir a ser um toque (não começar zoom/pan por causa deles). */
GFN(jboolean, nPending)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gGestureMutex);
    auto it = gGestures.find(h);
    return it != gGestures.end() && it->second->pending() ? JNI_TRUE : JNI_FALSE;
}
GFN(void, nReset)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gGestureMutex);
    auto it = gGestures.find(h);
    if (it != gGestures.end()) it->second->reset();
}
