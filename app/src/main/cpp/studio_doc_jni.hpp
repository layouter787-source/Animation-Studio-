// Ponte JNI do projeto em disco (objeto Kotlin com.animationstudio.data.NativeDoc; ver studio_pstore.hpp).
// O Kotlin só guarda o "handle" (Long): abre, entrega o que mudou, pede a gravação e lê. Incluído em studio_guides_jni.cpp.
#pragma once
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "studio_dedit.hpp"
#include "studio_dpaint.hpp"
#include "studio_dthumb.hpp"
#include "studio_pstore.hpp"

#define DFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_data_NativeDoc_##name

namespace {
std::mutex gDocMutex;
std::unordered_map<jlong, std::unique_ptr<studio::pstore::Project>> gDocs;
std::unordered_map<jlong, std::vector<uint8_t>> gDocBufs;
jlong gDocNext = 1;
/** Compositor de cada projeto aberto (cache de desenhos pintados); criado no primeiro pedido de frame. */
std::unordered_map<jlong, std::unique_ptr<studio::dpaint::DocRenderer>> gDocRend;
/** Desenho que está a ser entregue (para a cache o esquecer quando acaba). */
std::unordered_map<jlong, int64_t> gDocOpenDrawing;
/** Editor com histórico de cada projeto aberto (criado no primeiro pedido; ver studio_dedit_jni.hpp). */
std::unordered_map<jlong, std::unique_ptr<studio::dedit::Editor>> gDocEdit;
std::string gDocErr;

studio::pstore::Project* docOf(jlong h) {
    auto it = gDocs.find(h);
    return it == gDocs.end() ? nullptr : it->second.get();
}

/** Texto Java (UTF-16) -> UTF-8 verdadeiro (o "modificado" do JNI não serve para emojis). */
std::string docUtf8(JNIEnv* env, jstring s) {
    std::string out;
    if (s == nullptr) return out;
    const jsize n = env->GetStringLength(s);
    const jchar* c = env->GetStringChars(s, nullptr);
    if (c == nullptr) return out;
    for (jsize i = 0; i < n; ++i) {
        unsigned cp = c[i];
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < n && c[i + 1] >= 0xDC00 && c[i + 1] < 0xE000) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (c[i + 1] - 0xDC00);
            ++i;
        }
        if (cp < 0x80) out.push_back(static_cast<char>(cp));
        else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    env->ReleaseStringChars(s, c);
    return out;
}

/** UTF-8 -> texto Java; bytes inválidos viram U+FFFD. */
jstring docNewStr(JNIEnv* env, const std::string& u) {
    std::vector<jchar> out;
    out.reserve(u.size());
    size_t i = 0;
    while (i < u.size()) {
        const unsigned char b = static_cast<unsigned char>(u[i]);
        unsigned cp = 0xFFFD;
        size_t len = 1;
        if (b < 0x80) cp = b;
        else if ((b >> 5) == 6 && i + 1 < u.size() && (u[i + 1] & 0xC0) == 0x80) { cp = ((b & 0x1F) << 6) | (u[i + 1] & 0x3F); len = 2; }
        else if ((b >> 4) == 14 && i + 2 < u.size() && (u[i + 1] & 0xC0) == 0x80 && (u[i + 2] & 0xC0) == 0x80) {
            cp = ((b & 0x0F) << 12) | ((u[i + 1] & 0x3F) << 6) | (u[i + 2] & 0x3F);
            len = 3;
        } else if ((b >> 3) == 30 && i + 3 < u.size() && (u[i + 1] & 0xC0) == 0x80 && (u[i + 2] & 0xC0) == 0x80 && (u[i + 3] & 0xC0) == 0x80) {
            cp = ((b & 0x07) << 18) | ((u[i + 1] & 0x3F) << 12) | ((u[i + 2] & 0x3F) << 6) | (u[i + 3] & 0x3F);
            len = 4;
        }
        if (cp >= 0x10000 && cp <= 0x10FFFF) {
            cp -= 0x10000;
            out.push_back(static_cast<jchar>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<jchar>(0xDC00 + (cp & 0x3FF)));
        } else if (cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) {
            out.push_back(0xFFFD);
        } else {
            out.push_back(static_cast<jchar>(cp));
        }
        i += len;
    }
    return env->NewString(out.data(), static_cast<jsize>(out.size()));
}

jlongArray docLongs(JNIEnv* env, const std::vector<jlong>& v) {
    jlongArray a = env->NewLongArray(static_cast<jsize>(v.size()));
    if (!v.empty()) env->SetLongArrayRegion(a, 0, static_cast<jsize>(v.size()), v.data());
    return a;
}
jobjectArray docStrings(JNIEnv* env, const std::vector<std::string>& v) {
    jclass sc = env->FindClass("java/lang/String");
    jobjectArray a = env->NewObjectArray(static_cast<jsize>(v.size()), sc, nullptr);
    for (size_t i = 0; i < v.size(); ++i) {
        jstring s = docNewStr(env, v[i]);
        env->SetObjectArrayElement(a, static_cast<jsize>(i), s);
        env->DeleteLocalRef(s);
    }
    return a;
}
std::map<std::string, std::string> docPairs(JNIEnv* env, jobjectArray kv) {
    std::map<std::string, std::string> m;
    if (kv == nullptr) return m;
    const jsize n = env->GetArrayLength(kv);
    for (jsize i = 0; i + 1 < n; i += 2) {
        jstring k = static_cast<jstring>(env->GetObjectArrayElement(kv, i));
        jstring v = static_cast<jstring>(env->GetObjectArrayElement(kv, i + 1));
        m[docUtf8(env, k)] = docUtf8(env, v);
        env->DeleteLocalRef(k);
        env->DeleteLocalRef(v);
    }
    return m;
}
jlong docRegister(std::unique_ptr<studio::pstore::Project> p) {
    const jlong id = gDocNext++;
    gDocs[id] = std::move(p);
    return id;
}
}  // namespace

DFN(jstring, nLastError)(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> g(gDocMutex);
    return docNewStr(env, gDocErr);
}

/** Abre (ou cria, se [create]) um projeto. 0 = falhou (ver nLastError); o ficheiro que não abre não é tocado. */
DFN(jlong, nOpen)(JNIEnv* env, jclass, jstring path, jboolean create) {
    std::lock_guard<std::mutex> g(gDocMutex);
    auto p = std::make_unique<studio::pstore::Project>();
    const std::string pa = docUtf8(env, path);
    if (!(create ? p->create(pa) : p->open(pa))) { gDocErr = p->err; return 0; }
    return docRegister(std::move(p));
}
DFN(void, nClose)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    auto it = gDocs.find(h);
    gDocRend.erase(h);
    gDocEdit.erase(h);
    gDocOpenDrawing.erase(h);
    if (it != gDocs.end()) { it->second->close(); gDocs.erase(it); }
}

// ---- importação (aos pedaços, para o Kotlin poder mostrar o progresso da leitura) ----
DFN(jlong, nImportBegin)(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> g(gDocMutex);
    const jlong id = gDocNext++;
    gDocBufs[id] = {};
    return id;
}
DFN(void, nImportAppend)(JNIEnv* env, jclass, jlong buf, jbyteArray data, jint n) {
    std::lock_guard<std::mutex> g(gDocMutex);
    auto it = gDocBufs.find(buf);
    if (it == gDocBufs.end() || data == nullptr || n <= 0 || env->GetArrayLength(data) < n) return;
    const size_t at = it->second.size();
    it->second.resize(at + static_cast<size_t>(n));
    env->GetByteArrayRegion(data, 0, n, reinterpret_cast<jbyte*>(it->second.data() + at));
}
/** Converte o conteúdo lido (JSON v1 ou ficheiro de projeto) no ficheiro [dest]. Liberta o buffer. 0 = falhou. */
DFN(jlong, nImportFinish)(JNIEnv* env, jclass, jlong buf, jstring dest, jobjectArray fallback) {
    std::vector<uint8_t> bytes;
    {
        std::lock_guard<std::mutex> g(gDocMutex);
        auto it = gDocBufs.find(buf);
        if (it == gDocBufs.end()) return 0;
        bytes = std::move(it->second);
        gDocBufs.erase(it);
    }
    const std::string d = docUtf8(env, dest);
    const std::map<std::string, std::string> fb = docPairs(env, fallback);
    std::string err;
    std::unique_ptr<studio::pstore::Project> p = studio::pstore::Project::importBytes(bytes, d, fb, &err);
    std::lock_guard<std::mutex> g(gDocMutex);
    if (!p) { gDocErr = err; return 0; }
    return docRegister(std::move(p));
}
/** [recuperado (0/1), imagens descartadas, traços importados]; zeros se o projeto não veio de uma importação. */
DFN(jlongArray, nImportReport)(JNIEnv* env, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    std::vector<jlong> v = {0, 0, 0};
    if (p && p->importReport()) {
        v[0] = p->importReport()->recovered ? 1 : 0;
        v[1] = p->importReport()->droppedImages;
        v[2] = p->importReport()->strokes;
    }
    return docLongs(env, v);
}
/** Identidade do projeto (chave, valor, ...) lida do pequeno ficheiro ao lado, sem abrir o projeto; null se não existe. */
DFN(jobjectArray, nPeekInfo)(JNIEnv* env, jclass, jstring path) {
    std::map<std::string, std::string> m;
    if (!studio::pstore::Project::readInfo(docUtf8(env, path), &m)) return nullptr;
    std::vector<std::string> flat;
    for (const auto& kv : m) { flat.push_back(kv.first); flat.push_back(kv.second); }
    return docStrings(env, flat);
}

// ---- leitura ----
DFN(jobjectArray, nMeta)(JNIEnv* env, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    std::vector<std::string> flat;
    if (p) for (const auto& kv : p->doc.meta) { flat.push_back(kv.first); flat.push_back(kv.second); }
    return docStrings(env, flat);
}
/** [quadro atual, duração fixa, próximo id, duração efetiva, nº de camadas, registos ilegíveis, desenhos em falta, tamanho do ficheiro]. */
DFN(jlongArray, nScene)(JNIEnv* env, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    std::vector<jlong> v(8, 0);
    if (p) {
        v = {p->doc.currentFrame, p->doc.sceneLength, p->doc.nextId, p->doc.length(), static_cast<jlong>(p->doc.layers.size()),
             p->badRecords(), p->missingDrawings(), static_cast<jlong>(p->journal().index().fileSize)};
    }
    return docLongs(env, v);
}
/** [id, tipo, opacidade, visível, fim]. */
DFN(jlongArray, nLayer)(JNIEnv* env, jclass, jlong h, jint i) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    if (!p || i < 0 || static_cast<size_t>(i) >= p->doc.layers.size()) return docLongs(env, {});
    const studio::pdoc::Layer& l = p->doc.layers[static_cast<size_t>(i)];
    return docLongs(env, {l.id, l.kind, l.opacity, l.visible ? 1 : 0, l.tail});
}
DFN(jstring, nLayerName)(JNIEnv* env, jclass, jlong h, jint i) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    if (!p || i < 0 || static_cast<size_t>(i) >= p->doc.layers.size()) return docNewStr(env, "");
    return docNewStr(env, p->doc.layers[static_cast<size_t>(i)].name);
}
DFN(jlongArray, nLayerFrames)(JNIEnv* env, jclass, jlong h, jint i) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    if (!p || i < 0 || static_cast<size_t>(i) >= p->doc.layers.size()) return docLongs(env, {});
    const auto& f = p->doc.layers[static_cast<size_t>(i)].frames;
    return docLongs(env, std::vector<jlong>(f.begin(), f.end()));
}
/** Desenho que a camada mostra em cada instante 0..n-1 (o C++ resolve o que acontece depois do último frame); -1 = nada. */
DFN(jlongArray, nLayerCels)(JNIEnv* env, jclass, jlong h, jint i, jint n) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    if (!p || i < 0 || n < 0 || static_cast<size_t>(i) >= p->doc.layers.size()) return docLongs(env, {});
    const studio::pdoc::Layer& l = p->doc.layers[static_cast<size_t>(i)];
    std::vector<jlong> v(static_cast<size_t>(n));
    for (jint t = 0; t < n; ++t) v[static_cast<size_t>(t)] = l.drawingAt(t);
    return docLongs(env, v);
}
DFN(jlongArray, nLayerDrawings)(JNIEnv* env, jclass, jlong h, jint i) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    if (!p || i < 0 || static_cast<size_t>(i) >= p->doc.layers.size()) return docLongs(env, {});
    const auto& f = p->doc.layers[static_cast<size_t>(i)].drawingIds;
    return docLongs(env, std::vector<jlong>(f.begin(), f.end()));
}
DFN(jint, nDrawingStrokes)(JNIEnv*, jclass, jlong h, jlong did) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    if (!p) return -1;
    auto it = p->doc.drawings.find(did);
    return it == p->doc.drawings.end() ? -1 : static_cast<jint>(it->second.strokes.size());
}
/** Traço i do desenho: [FloatArray(largura, ponta, dureza), IntArray(cor, apagar, modo), String pincel, FloatArray xy,
 *  FloatArray pressão ou null, FloatArray tempo ou null, IntArray preenchimento ou null, ByteArray png ou null, FloatArray imagem(8) ou null]. */
DFN(jobjectArray, nStroke)(JNIEnv* env, jclass, jlong h, jlong did, jint i) {
    studio::pstore::StrokeOut so;
    {
        std::lock_guard<std::mutex> g(gDocMutex);
        studio::pstore::Project* p = docOf(h);
        if (!p || i < 0 || !p->strokeAt(did, static_cast<size_t>(i), &so)) return nullptr;
    }
    const studio::pdoc::Stroke& s = so.s;
    jclass oc = env->FindClass("java/lang/Object");
    jobjectArray out = env->NewObjectArray(9, oc, nullptr);
    auto setF = [&](int idx, const std::vector<float>& v) {
        jfloatArray a = env->NewFloatArray(static_cast<jsize>(v.size()));
        if (!v.empty()) env->SetFloatArrayRegion(a, 0, static_cast<jsize>(v.size()), v.data());
        env->SetObjectArrayElement(out, idx, a);
        env->DeleteLocalRef(a);
    };
    auto setI = [&](int idx, const std::vector<jint>& v) {
        jintArray a = env->NewIntArray(static_cast<jsize>(v.size()));
        if (!v.empty()) env->SetIntArrayRegion(a, 0, static_cast<jsize>(v.size()), v.data());
        env->SetObjectArrayElement(out, idx, a);
        env->DeleteLocalRef(a);
    };
    setF(0, {s.width, s.taper, s.hardness});
    setI(1, {static_cast<jint>(s.color), s.erase ? 1 : 0, s.mode});
    jstring br = docNewStr(env, s.brush);
    env->SetObjectArrayElement(out, 2, br);
    env->DeleteLocalRef(br);
    std::vector<float> xy, pr, tm;
    bool anyP = false, anyT = false;
    for (const studio::pdoc::Pt& q : s.pts) {
        xy.push_back(q.x); xy.push_back(q.y); pr.push_back(q.p); tm.push_back(q.t);
        if (q.p != 1.f) anyP = true;
        if (q.t != 0.f) anyT = true;
    }
    setF(3, xy);
    if (anyP) setF(4, pr);
    if (anyT) setF(5, tm);
    if (so.hasFill) {
        std::vector<jint> f = {so.fill.x, so.fill.y, so.fill.w, so.fill.h, 0};
        std::memcpy(&f[4], &so.fill.unit, 4);
        for (int32_t r : so.fill.runs) f.push_back(r);
        setI(6, f);
    }
    if (so.hasImage) {
        jbyteArray b = env->NewByteArray(static_cast<jsize>(so.image.png.size()));
        if (!so.image.png.empty()) env->SetByteArrayRegion(b, 0, static_cast<jsize>(so.image.png.size()), reinterpret_cast<const jbyte*>(so.image.png.data()));
        env->SetObjectArrayElement(out, 7, b);
        env->DeleteLocalRef(b);
        setF(8, {static_cast<float>(so.image.w), static_cast<float>(so.image.h), so.image.m[0], so.image.m[1], so.image.m[2], so.image.m[3], so.image.m[4], so.image.m[5]});
    }
    return out;
}

// ---- entrega do que mudou ----
DFN(void, nSetMeta)(JNIEnv* env, jclass, jlong h, jstring k, jstring v) {
    const std::string ks = docUtf8(env, k), vs = docUtf8(env, v);
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::pstore::Project* p = docOf(h)) p->setMeta(ks, vs);
}
DFN(void, nSetScene)(JNIEnv*, jclass, jlong h, jint current, jint sceneLength, jlong nextId) {
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::pstore::Project* p = docOf(h)) p->setScene(current, sceneLength, nextId);
}
DFN(void, nSetLayer)(JNIEnv* env, jclass, jlong h, jint index, jlong id, jstring name, jint kind, jint opacity, jboolean visible, jint tail,
                     jlongArray frames, jlongArray drawingIds) {
    if (index < 0) return;
    studio::pdoc::Layer l;
    l.id = id;
    l.name = docUtf8(env, name);
    l.kind = kind;
    l.opacity = opacity;
    l.visible = visible != JNI_FALSE;
    l.tail = tail;
    auto readLongs = [&](jlongArray a, std::vector<int64_t>* out) {
        if (a == nullptr) return;
        const jsize n = env->GetArrayLength(a);
        std::vector<jlong> tmp(static_cast<size_t>(n));
        if (n > 0) env->GetLongArrayRegion(a, 0, n, tmp.data());
        out->assign(tmp.begin(), tmp.end());
    };
    readLongs(frames, &l.frames);
    readLongs(drawingIds, &l.drawingIds);
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::pstore::Project* p = docOf(h)) p->setLayer(static_cast<size_t>(index), l);
}
DFN(void, nTrimLayers)(JNIEnv*, jclass, jlong h, jint n) {
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::pstore::Project* p = docOf(h)) p->trimLayers(n < 0 ? 0 : static_cast<size_t>(n));
}
DFN(void, nBeginDrawing)(JNIEnv*, jclass, jlong h, jlong id) {
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::pstore::Project* p = docOf(h)) {
        p->beginDrawing(id);
        gDocOpenDrawing[h] = id;
        auto r = gDocRend.find(h);
        if (r != gDocRend.end()) r->second->drawingChanged(id);
    }
}
/** Um traço vindo do Kotlin, com os dados guardados (a StrokeIn aponta para eles). */
struct DocStrokeArgs {
    std::vector<float> xy, p, t, img;
    std::vector<int32_t> fill;
    std::vector<uint8_t> png;
    studio::pstore::StrokeIn in;
    bool ok = false;
};
void docParseStroke(JNIEnv* env, DocStrokeArgs* a, jint color, jfloat width, jfloat taper, jfloat hardness, jboolean erase, jint mode,
                    jstring brush, jfloatArray xy, jfloatArray pressure, jfloatArray time, jintArray fill, jbyteArray png, jfloatArray img) {
    if (xy == nullptr) return;
    const jsize n2 = env->GetArrayLength(xy);
    const size_t n = static_cast<size_t>(n2 / 2);
    a->xy.resize(static_cast<size_t>(n2));
    if (n2 > 0) env->GetFloatArrayRegion(xy, 0, n2, a->xy.data());
    auto readF = [&](jfloatArray arr, size_t want, std::vector<float>* out) {
        if (arr == nullptr || static_cast<size_t>(env->GetArrayLength(arr)) < want) return;
        out->resize(want);
        if (want > 0) env->GetFloatArrayRegion(arr, 0, static_cast<jsize>(want), out->data());
    };
    readF(pressure, n, &a->p);
    readF(time, n, &a->t);
    readF(img, 8, &a->img);
    if (fill != nullptr) {
        const jsize m = env->GetArrayLength(fill);
        a->fill.resize(static_cast<size_t>(m));
        if (m > 0) env->GetIntArrayRegion(fill, 0, m, reinterpret_cast<jint*>(a->fill.data()));
    }
    if (png != nullptr) {
        const jsize m = env->GetArrayLength(png);
        a->png.resize(static_cast<size_t>(m));
        if (m > 0) env->GetByteArrayRegion(png, 0, m, reinterpret_cast<jbyte*>(a->png.data()));
    }
    studio::pstore::StrokeIn& s = a->in;
    s.color = static_cast<uint32_t>(color);
    s.width = width; s.taper = taper; s.hardness = hardness;
    s.erase = erase != JNI_FALSE;
    s.mode = mode;
    s.brush = docUtf8(env, brush);
    s.xy = a->xy.data();
    s.n = n;
    s.pressure = a->p.empty() ? nullptr : a->p.data();
    s.time = a->t.empty() ? nullptr : a->t.data();
    s.fill = a->fill.empty() ? nullptr : a->fill.data();
    s.fillLen = a->fill.size();
    s.png = a->png.empty() ? nullptr : a->png.data();
    s.pngLen = a->png.size();
    s.img = a->img.empty() ? nullptr : a->img.data();
    a->ok = true;
}

DFN(jboolean, nAddStroke)(JNIEnv* env, jclass, jlong h, jint color, jfloat width, jfloat taper, jfloat hardness, jboolean erase, jint mode,
                          jstring brush, jfloatArray xy, jfloatArray pressure, jfloatArray time, jintArray fill, jbyteArray png, jfloatArray img) {
    DocStrokeArgs a;
    docParseStroke(env, &a, color, width, taper, hardness, erase, mode, brush, xy, pressure, time, fill, png, img);
    if (!a.ok) return JNI_FALSE;
    const studio::pstore::StrokeIn& s = a.in;
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    return p && p->addStroke(s) ? JNI_TRUE : JNI_FALSE;
}
DFN(void, nEndDrawing)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::pstore::Project* p = docOf(h)) {
        p->endDrawing();
        auto r = gDocRend.find(h);
        auto o = gDocOpenDrawing.find(h);
        if (r != gDocRend.end() && o != gDocOpenDrawing.end()) r->second->drawingChanged(o->second);
        if (o != gDocOpenDrawing.end()) gDocOpenDrawing.erase(o);
    }
}
DFN(void, nKeepDrawings)(JNIEnv* env, jclass, jlong h, jlongArray ids) {
    std::vector<int64_t> keep;
    if (ids != nullptr) {
        const jsize n = env->GetArrayLength(ids);
        std::vector<jlong> tmp(static_cast<size_t>(n));
        if (n > 0) env->GetLongArrayRegion(ids, 0, n, tmp.data());
        keep.assign(tmp.begin(), tmp.end());
    }
    std::lock_guard<std::mutex> g(gDocMutex);
    if (studio::pstore::Project* p = docOf(h)) {
        p->keepDrawings(keep);
        gDocRend.erase(h);  // desenhos apagados: a cache recomeça
        gDocEdit.erase(h);  // o histórico refere desenhos que já não existem
    }
}
/**
 * Compõe o frame [frame] do projeto numa folha de [w] x [h] píxeis e escreve-o em [out] como ARGB (o formato de Bitmap.setPixels).
 * Camadas independentes, "depois do fim" de cada camada e cache de desenhos: o mesmo frame ou um frame com os mesmos desenhos
 * não repinta nada. Devolve false se o projeto não está aberto ou [out] é pequeno.
 */
DFN(jboolean, nRenderFrame)(JNIEnv* env, jclass, jlong h, jint frame, jint w, jint hgt, jintArray out) {
    if (out == nullptr || w < 1 || hgt < 1 || w > 8192 || hgt > 8192) return JNI_FALSE;
    if (static_cast<int64_t>(env->GetArrayLength(out)) < static_cast<int64_t>(w) * hgt) return JNI_FALSE;
    std::vector<jint> argb;
    {
        std::lock_guard<std::mutex> g(gDocMutex);
        studio::pstore::Project* p = docOf(h);
        if (!p) return JNI_FALSE;
        auto& r = gDocRend[h];
        if (!r || r->compositor().width() != w || r->compositor().height() != hgt) r = std::make_unique<studio::dpaint::DocRenderer>(p, w, hgt);
        r->render(frame);
        const std::vector<uint8_t>& px = r->pixels();
        argb.resize(static_cast<size_t>(w) * hgt);
        for (size_t i = 0; i < argb.size(); ++i)
            argb[i] = static_cast<jint>(0xFF000000u | (static_cast<uint32_t>(px[i * 4]) << 16) | (static_cast<uint32_t>(px[i * 4 + 1]) << 8) | px[i * 4 + 2]);
    }
    env->SetIntArrayRegion(out, 0, static_cast<jsize>(argb.size()), argb.data());
    return JNI_TRUE;
}
/**
 * Miniatura do frame [frame]: compõe a folha de [w] x [hgt] (com a cache de desenhos) e reduz por média de área para caber em
 * [maxW] x [maxH]. Devolve [largura, altura, ARGB...] ou null se o projeto não está aberto.
 */
DFN(jintArray, nThumbFrame)(JNIEnv* env, jclass, jlong h, jint frame, jint w, jint hgt, jint maxW, jint maxH) {
    if (w < 1 || hgt < 1 || w > 8192 || hgt > 8192 || maxW < 1 || maxH < 1 || maxW > 4096 || maxH > 4096) return nullptr;
    int tw = 1, th = 1;
    studio::dthumb::fit(w, hgt, maxW, maxH, &tw, &th);
    std::vector<jint> res(2 + static_cast<size_t>(tw) * th);
    res[0] = tw;
    res[1] = th;
    {
        std::lock_guard<std::mutex> g(gDocMutex);
        studio::pstore::Project* p = docOf(h);
        if (!p) return nullptr;
        auto& r = gDocRend[h];
        if (!r || r->compositor().width() != w || r->compositor().height() != hgt) r = std::make_unique<studio::dpaint::DocRenderer>(p, w, hgt);
        r->render(frame);
        std::vector<uint8_t> small(static_cast<size_t>(tw) * th * 4);
        studio::dthumb::downscale(r->pixels().data(), w, hgt, small.data(), tw, th);
        for (size_t i = 0; i < static_cast<size_t>(tw) * th; ++i)
            res[2 + i] = static_cast<jint>(0xFF000000u | (static_cast<uint32_t>(small[i * 4]) << 16) | (static_cast<uint32_t>(small[i * 4 + 1]) << 8) | small[i * 4 + 2]);
    }
    jintArray out = env->NewIntArray(static_cast<jsize>(res.size()));
    if (out) env->SetIntArrayRegion(out, 0, static_cast<jsize>(res.size()), res.data());
    return out;
}
/** Grava o que mudou. [ok, registos escritos, bytes, tamanho do ficheiro, compactou]. */
DFN(jlongArray, nCommit)(JNIEnv* env, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gDocMutex);
    studio::pstore::Project* p = docOf(h);
    if (!p) { gDocErr = "projeto não aberto"; return docLongs(env, {0, 0, 0, 0, 0}); }
    const studio::pstore::CommitStats st = p->commit();
    if (!st.ok) gDocErr = st.err;
    return docLongs(env, {st.ok ? 1 : 0, static_cast<jlong>(st.records), static_cast<jlong>(st.bytes), static_cast<jlong>(st.fileSize), st.compacted ? 1 : 0});
}
