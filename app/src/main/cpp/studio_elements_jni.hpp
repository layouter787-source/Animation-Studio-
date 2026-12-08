// JNI do Smart Element Selection. Os IDs são tokens de traços fornecidos pelo domínio Kotlin.
#pragma once
#include <jni.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "studio_elements.hpp"

#define SEFN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animationstudio_domain_NativeSmartElements_##name

SEFN(jlongArray, nSelectAt)(JNIEnv* env, jclass, jlongArray idsArray, jintArray offsetsArray,
                            jfloatArray xyArray, jfloatArray widthsArray,
                            jfloat tapX, jfloat tapY, jfloat hitRadius, jfloat touchGap, jfloat ambiguityDelta, jfloat visibleJoinScale) {
    auto empty = [&]() -> jlongArray {
        jlong values[6] = {0,0,0,0,0,0};
        jlongArray out = env->NewLongArray(6);
        if (out) env->SetLongArrayRegion(out, 0, 6, values);
        return out;
    };
    if (!idsArray || !offsetsArray || !xyArray || !widthsArray ||
        !std::isfinite(tapX) || !std::isfinite(tapY)) return empty();

    const jsize n = env->GetArrayLength(idsArray);
    if (n <= 0 || n > 200000 || env->GetArrayLength(offsetsArray) != n + 1 ||
        env->GetArrayLength(widthsArray) != n) return empty();

    std::vector<jlong> ids(static_cast<size_t>(n));
    std::vector<jint> offsets(static_cast<size_t>(n) + 1);
    std::vector<jfloat> widths(static_cast<size_t>(n));
    env->GetLongArrayRegion(idsArray, 0, n, ids.data());
    env->GetIntArrayRegion(offsetsArray, 0, n + 1, offsets.data());
    env->GetFloatArrayRegion(widthsArray, 0, n, widths.data());

    const jsize xyCount = env->GetArrayLength(xyArray);
    if (xyCount <= 0 || (xyCount & 1) != 0 || xyCount > 4000000 ||
        offsets.front() != 0 || offsets.back() != xyCount / 2) return empty();
    std::vector<jfloat> xy(static_cast<size_t>(xyCount));
    env->GetFloatArrayRegion(xyArray, 0, xyCount, xy.data());

    std::vector<studio::elements::StrokeView> strokes;
    strokes.reserve(static_cast<size_t>(n));
    for (jsize i = 0; i < n; ++i) {
        if (offsets[static_cast<size_t>(i)] < 0 ||
            offsets[static_cast<size_t>(i + 1)] <= offsets[static_cast<size_t>(i)] ||
            offsets[static_cast<size_t>(i + 1)] > xyCount / 2) return empty();
        studio::elements::StrokeView s;
        s.id = static_cast<int64_t>(ids[static_cast<size_t>(i)]);
        s.width = widths[static_cast<size_t>(i)];
        const jint start = offsets[static_cast<size_t>(i)];
        const jint end = offsets[static_cast<size_t>(i + 1)];
        s.points.reserve(static_cast<size_t>(end - start));
        for (jint p = start; p < end; ++p)
            s.points.push_back({xy[static_cast<size_t>(p) * 2], xy[static_cast<size_t>(p) * 2 + 1]});
        strokes.push_back(std::move(s));
    }

    studio::elements::Config cfg;
    cfg.hitRadius = hitRadius;
    cfg.touchGap = touchGap;
    cfg.ambiguityDelta = ambiguityDelta;
    cfg.visibleJoinScale = visibleJoinScale;
    const auto result = studio::elements::selectAt(strokes, {tapX, tapY}, cfg);

    std::vector<jlong> values;
    values.reserve(6 + result.strokeIds.size());
    values.push_back(result.found ? 1 : 0);
    values.push_back(result.ambiguous ? 1 : 0);
    values.push_back(static_cast<jlong>(std::lround(std::max(0.f, std::min(1.f, result.confidence)) * 1000000.f)));
    values.push_back(static_cast<jlong>(result.seedStrokeId));
    values.push_back(static_cast<jlong>(result.elementKey));
    values.push_back(static_cast<jlong>(result.strokeIds.size()));
    for (int64_t id : result.strokeIds) values.push_back(static_cast<jlong>(id));

    jlongArray out = env->NewLongArray(static_cast<jsize>(values.size()));
    if (out && !values.empty()) env->SetLongArrayRegion(out, 0, static_cast<jsize>(values.size()), values.data());
    return out;
}
