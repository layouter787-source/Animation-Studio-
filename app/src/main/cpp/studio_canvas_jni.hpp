// Ponte JNI do motor do canvas (objeto Kotlin NativeCanvas): camadas em tiles + sessão de traço + desfazer, tudo no C++.
// O Kotlin guarda só os "handles" (Long) e pede os píxeis do retângulo alterado para os mostrar. Incluído no fim de
// studio_guides_jni.cpp (usa floats()).
#pragma once
#include <memory>
#include <mutex>
#include <unordered_map>

#include "studio_session.hpp"
#include "studio_brushspec.hpp"
#include "studio_image.hpp"
#include "studio_png.hpp"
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
struct CvImage {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
};
std::mutex gCvMutex;
std::unordered_map<jlong, std::unique_ptr<CvImage>> gCvImages;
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
/** Reduz a camada (folha sw x sh) para rw x rh (rw <= sw, rh <= sh) por média de área, só na parte que cobre o retângulo [x0,x1)x[y0,y1) da folha.
 *  Devolve [dx0, dy0, dx1, dy1, píxeis...]: o retângulo (na imagem reduzida) e os seus píxeis ARGB não premultiplicados, linha a linha.
 *  Com x1 <= x0 (ou fora da folha) devolve só o retângulo vazio. Para o retângulo inteiro da folha usa-se (0, 0, sw, sh). */
CVFN(jintArray, nDownscale)(JNIEnv* env, jclass, jlong layer, jint rw, jint rh, jint x0, jint y0, jint x1, jint y1) {
    auto emptyOut = [&]() {
        jintArray o = env->NewIntArray(4);
        jint z[4] = {0, 0, 0, 0};
        env->SetIntArrayRegion(o, 0, 4, z);
        return o;
    };
    std::vector<jint> out;
    int dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;
    {
        std::lock_guard<std::mutex> g(gCvMutex);
        CvLayer* l = cvLayer(layer);
        if (!l || rw < 1 || rh < 1) return emptyOut();
        const int sw = l->layer.width(), sh = l->layer.height();
        if (rw > sw || rh > sh) return emptyOut();
        x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(sw, x1); y1 = std::min(sh, y1);
        if (x1 <= x0 || y1 <= y0) return emptyOut();
        const double kx = static_cast<double>(rw) / sw, ky = static_cast<double>(rh) / sh;
        dx0 = std::max(0, static_cast<int>(std::floor(x0 * kx)));
        dy0 = std::max(0, static_cast<int>(std::floor(y0 * ky)));
        dx1 = std::min(rw, static_cast<int>(std::ceil(x1 * kx)));
        dy1 = std::min(rh, static_cast<int>(std::ceil(y1 * ky)));
        if (dx1 <= dx0 || dy1 <= dy0) return emptyOut();
        const int ow = dx1 - dx0, oh = dy1 - dy0;
        out.assign(4 + static_cast<size_t>(ow) * oh, 0);
        out[0] = dx0; out[1] = dy0; out[2] = dx1; out[3] = dy1;
        for (int j = 0; j < oh; ++j) {
            const double sy0 = (dy0 + j) / ky, sy1 = (dy0 + j + 1) / ky;
            const int ya = static_cast<int>(std::floor(sy0)), yb = std::min(sh, static_cast<int>(std::ceil(sy1)));
            for (int i = 0; i < ow; ++i) {
                const double sx0 = (dx0 + i) / kx, sx1 = (dx0 + i + 1) / kx;
                const int xa = static_cast<int>(std::floor(sx0)), xb = std::min(sw, static_cast<int>(std::ceil(sx1)));
                double acc[4] = {0, 0, 0, 0}, wsum = 0;
                for (int y = ya; y < yb; ++y) {
                    const double wy = std::min<double>(y + 1, sy1) - std::max<double>(y, sy0);
                    if (wy <= 0) continue;
                    for (int x = xa; x < xb; ++x) {
                        const double wx = std::min<double>(x + 1, sx1) - std::max<double>(x, sx0);
                        if (wx <= 0) continue;
                        uint8_t p[4];
                        l->layer.pixel(x, y, p);
                        const double wgt = wx * wy;
                        for (int c = 0; c < 4; ++c) acc[c] += p[c] * wgt;
                        wsum += wgt;
                    }
                }
                if (wsum <= 0) continue;
                const double a = acc[3] / wsum;
                if (a < 0.5) continue;  // transparente
                const int ia = std::min(255, static_cast<int>(std::lround(a)));
                int rgb[3];
                for (int c = 0; c < 3; ++c) {
                    const double v = (acc[c] / wsum) * 255.0 / std::max(1.0, a);  // premultiplicado -> reto
                    rgb[c] = std::min(255, std::max(0, static_cast<int>(std::lround(v))));
                }
                out[4 + static_cast<size_t>(j) * ow + i] = static_cast<jint>((static_cast<uint32_t>(ia) << 24) | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2]);
            }
        }
    }
    jintArray o = env->NewIntArray(static_cast<jsize>(out.size()));
    env->SetIntArrayRegion(o, 0, static_cast<jsize>(out.size()), out.data());
    return o;
}
/** Pinta um traço gravado pelo id do pincel do catálogo C++ (studio_catalog.hpp): o Kotlin só diz qual é o pincel, a cor, a espessura e os
 *  pontos. pts: n x (x, y, pressão, ms). Devolve o retângulo alterado (vazio se o pincel ainda não é desenhado por este motor). */
CVFN(jintArray, nRenderBrush)(JNIEnv* env, jclass, jlong layer, jstring brush, jint colorArgb, jfloat width, jfloat taper, jfloat hardness,
                              jboolean erase, jint mode, jboolean taperEnds, jboolean live, jfloatArray pts, jint n, jboolean undo) {
    if (pts == nullptr || n < 1 || env->GetArrayLength(pts) < n * 4) return cvRect(env, {});
    std::string id;
    if (brush != nullptr) {
        const char* c = env->GetStringUTFChars(brush, nullptr);
        if (c) { id = c; env->ReleaseStringUTFChars(brush, c); }
    }
    std::vector<jfloat> raw(static_cast<size_t>(n) * 4);
    env->GetFloatArrayRegion(pts, 0, n * 4, raw.data());
    std::vector<studio::stroke::Pt> P(static_cast<size_t>(n));
    for (jint i = 0; i < n; ++i) P[i] = {raw[i * 4], raw[i * 4 + 1], raw[i * 4 + 2], raw[i * 4 + 3]};
    studio::brushspec::StrokeInfo info;
    info.colorArgb = static_cast<uint32_t>(colorArgb); info.width = width; info.taper = taper; info.hardness = hardness;
    info.erase = erase; info.mode = mode; info.brush = id.c_str();
    studio::stroke::Spec S;
    if (!studio::brushspec::make(info, P, taperEnds, live, &S)) return cvRect(env, {});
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
/** Descodifica um PNG em C++ e guarda os píxeis; devolve o handle (0 se o PNG é inválido). Tamanho com nImageSize. */
CVFN(jlong, nImageLoad)(JNIEnv* env, jclass, jbyteArray png) {
    if (png == nullptr) return 0;
    const jsize n = env->GetArrayLength(png);
    if (n < 33) return 0;
    std::vector<uint8_t> bytes(static_cast<size_t>(n));
    env->GetByteArrayRegion(png, 0, n, reinterpret_cast<jbyte*>(bytes.data()));
    studio::png::Image im;
    if (!studio::png::decode(bytes.data(), bytes.size(), &im)) return 0;
    auto c = std::make_unique<CvImage>();
    c->w = im.w; c->h = im.h; c->rgba = std::move(im.rgba);
    std::lock_guard<std::mutex> g(gCvMutex);
    const jlong id = gCvNext++;
    gCvImages[id] = std::move(c);
    return id;
}
CVFN(void, nImageDestroy)(JNIEnv*, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gCvMutex);
    gCvImages.erase(h);
}
/** [largura, altura] da imagem, ou [0, 0]. */
CVFN(jintArray, nImageSize)(JNIEnv* env, jclass, jlong h) {
    std::lock_guard<std::mutex> g(gCvMutex);
    auto it = gCvImages.find(h);
    jint v[2] = {it == gCvImages.end() ? 0 : it->second->w, it == gCvImages.end() ? 0 : it->second->h};
    jintArray out = env->NewIntArray(2);
    env->SetIntArrayRegion(out, 0, 2, v);
    return out;
}
/** Põe a imagem na camada com a transformação m (a, b, c, d, tx, ty: x' = a x + c y + tx, y' = b x + d y + ty). tint: ARGB (0 = sem tingimento;
 *  só os 24 bits da cor contam); mode 0 normal, 1 só onde há tinta, 2 por trás; erase apaga pelo alfa da imagem. Devolve o retângulo alterado. */
CVFN(jintArray, nImageDraw)(JNIEnv* env, jclass, jlong layer, jlong image, jfloatArray m, jfloat alpha, jint mode, jboolean erase, jint tint, jboolean undo) {
    if (m == nullptr || env->GetArrayLength(m) < 6) return cvRect(env, {});
    jfloat f[6];
    env->GetFloatArrayRegion(m, 0, 6, f);
    std::lock_guard<std::mutex> g(gCvMutex);
    CvLayer* l = cvLayer(layer);
    auto it = gCvImages.find(image);
    if (!l || it == gCvImages.end()) return cvRect(env, {});
    studio::image::Affine a;
    a.a = f[0]; a.b = f[1]; a.c = f[2]; a.d = f[3]; a.tx = f[4]; a.ty = f[5];
    const uint8_t t[3] = {static_cast<uint8_t>((tint >> 16) & 255), static_cast<uint8_t>((tint >> 8) & 255), static_cast<uint8_t>(tint & 255)};
    const auto op = erase ? studio::canvas::Layer::ERASE : mode == 1 ? studio::canvas::Layer::ATOP : mode == 2 ? studio::canvas::Layer::UNDER : studio::canvas::Layer::OVER;
    l->layer.beginStroke();
    const studio::canvas::Rect r = studio::image::draw(l->layer, it->second->rgba.data(), it->second->w, it->second->h, a, alpha, op, tint != 0 ? t : nullptr);
    studio::canvas::Layer::UndoStep u = l->layer.endStroke();
    if (undo) {
        l->undo.push_back(std::move(u));
        l->redo.clear();
        if (l->undo.size() > 100) l->undo.erase(l->undo.begin());
    }
    return cvRect(env, r);
}
