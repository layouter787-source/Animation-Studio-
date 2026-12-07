#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <vector>
#include "studio_mesh.hpp"
#include "studio_rig.hpp"

namespace studio::skin {
constexpr float kTwoPi = 6.2831853071795864769f;

struct BoneCurve {
    size_t boneIndex = 0;
    std::vector<rig::CurvePoint> rest;
    std::vector<rig::CurvePoint> current;
    std::vector<float> restTangents;
    std::vector<float> currentTangents;
};

struct Correspondence {
    float distance = std::numeric_limits<float>::max();
    float restX = 0.f;
    float restY = 0.f;
    float currentX = 0.f;
    float currentY = 0.f;
    float angleDelta = 0.f;
};

inline float interpolateAngle(float a, float b, float t) {
    return a + std::remainder(b - a, kTwoPi) * t;
}

inline std::vector<float> curveTangents(const std::vector<rig::CurvePoint>& points) {
    std::vector<float> tangents(points.size(), 0.f);
    if (points.size() < 2) return tangents;
    for (size_t i = 0; i < points.size(); ++i) {
        const size_t before = i == 0 ? 0 : i - 1;
        const size_t after = std::min(points.size() - 1, i + 1);
        const float dx = points[after].first - points[before].first;
        const float dy = points[after].second - points[before].second;
        tangents[i] = std::atan2(dy, dx);
    }
    return tangents;
}

/**
 * Encontra a posição correspondente nas curvas de repouso e de pose.
 *
 * Importante: a curva inteira pertence a um único osso lógico. As suas
 * subdivisões servem apenas para localizar e interpolar a transformação
 * local; nunca são tratadas como ossos independentes nem acumulam pesos.
 */
inline Correspondence correspondenceAt(float px, float py, const BoneCurve& curve) {
    Correspondence best;
    if (curve.rest.size() < 2 || curve.rest.size() != curve.current.size()) return best;

    for (size_t i = 0; i + 1 < curve.rest.size(); ++i) {
        const auto& r0 = curve.rest[i];
        const auto& r1 = curve.rest[i + 1];
        const float vx = r1.first - r0.first;
        const float vy = r1.second - r0.second;
        const float length2 = vx * vx + vy * vy;
        float t = length2 > 1e-8f ?
            ((px - r0.first) * vx + (py - r0.second) * vy) / length2 : 0.f;
        t = std::max(0.f, std::min(1.f, t));

        const float rx = r0.first + vx * t;
        const float ry = r0.second + vy * t;
        const float distance = std::hypot(px - rx, py - ry);
        if (distance >= best.distance) continue;

        const auto& c0 = curve.current[i];
        const auto& c1 = curve.current[i + 1];
        const float restTangent = interpolateAngle(curve.restTangents[i], curve.restTangents[i + 1], t);
        const float currentTangent = interpolateAngle(curve.currentTangents[i], curve.currentTangents[i + 1], t);
        best.distance = distance;
        best.restX = rx;
        best.restY = ry;
        best.currentX = c0.first + (c1.first - c0.first) * t;
        best.currentY = c0.second + (c1.second - c0.second) * t;
        best.angleDelta = std::remainder(currentTangent - restTangent, kTwoPi);
    }
    return best;
}

inline bool pose(const std::vector<mesh::P>& rest, const std::vector<rig::World>& restPose,
                 const std::vector<rig::World>& currentPose, const std::vector<rig::Bone>& bones,
                 const std::vector<rig::WeightStamp>& stamps, std::vector<mesh::P>& out) {
    if (restPose.empty() || currentPose.empty() || bones.empty()) return false;

    std::map<int, const rig::World*> restById, currentById;
    for (const auto& w : restPose) restById[w.id] = &w;
    for (const auto& w : currentPose) currentById[w.id] = &w;

    std::vector<BoneCurve> curves;
    std::vector<std::vector<size_t>> curveIndicesByBone(bones.size());
    for (size_t bi = 0; bi < bones.size(); ++bi) {
        if (!restById.count(bones[bi].id) || !currentById.count(bones[bi].id)) continue;
        BoneCurve curve;
        curve.boneIndex = bi;
        curve.rest = rig::curvePointsForBone(bones[bi], restPose, bones);
        curve.current = rig::curvePointsForBone(bones[bi], currentPose, bones);
        if (curve.rest.size() < 2 || curve.rest.size() != curve.current.size()) continue;
        curve.restTangents = curveTangents(curve.rest);
        curve.currentTangents = curveTangents(curve.current);
        curveIndicesByBone[bi].push_back(curves.size());
        curves.push_back(std::move(curve));
    }
    if (curves.empty()) return false;

    std::map<int, size_t> indexById;
    for (size_t i = 0; i < bones.size(); ++i) indexById[bones[i].id] = i;

    out.resize(rest.size());
    std::vector<float> boneWeights(curves.size(), 0.f);
    std::vector<float> painted(bones.size(), 0.f);
    std::vector<Correspondence> matches(curves.size());

    for (size_t pi = 0; pi < rest.size(); ++pi) {
        const auto p = rest[pi];
        std::fill(boneWeights.begin(), boneWeights.end(), 0.f);
        std::fill(painted.begin(), painted.end(), 0.f);
        for (const auto& stamp : stamps) {
            const auto it = indexById.find(stamp.bone);
            if (it == indexById.end() || stamp.radius <= 0.f || stamp.value == 0.f) continue;
            const float d = std::hypot(p.x - stamp.x, p.y - stamp.y);
            if (d >= stamp.radius) continue;
            const float q = 1.f - d / stamp.radius;
            painted[it->second] = std::max(-1.f, std::min(1.f, painted[it->second] + stamp.value * q * q));
        }

        float total = 0.f;
        for (size_t ci = 0; ci < curves.size(); ++ci) {
            const auto& curve = curves[ci];
            const auto& bone = bones[curve.boneIndex];
            const Correspondence match = correspondenceAt(p.x, p.y, curve);
            matches[ci] = match;
            if (!std::isfinite(match.distance)) continue;

            // Influência automática limitada à vizinhança do osso.
            const float automaticRadius = std::max(24.f, std::min(140.f, bone.len * 0.72f));
            const float radius = bone.influenceRadius > 0.f ? bone.influenceRadius : automaticRadius;
            if (match.distance >= radius && painted[curve.boneIndex] <= 0.f) continue;

            const float q = std::max(0.f, std::min(1.f, 1.f - match.distance / radius));
            float weight = q * q * (3.f - 2.f * q);
            if (painted[curve.boneIndex] > 0.f) weight = std::max(weight, painted[curve.boneIndex]);
            else if (painted[curve.boneIndex] < 0.f) weight *= 1.f + painted[curve.boneIndex];
            boneWeights[ci] = weight;
            total += weight;
        }

        if (total < 1e-8f) {
            out[pi] = p;
            continue;
        }

        // Mantém a influência neutra fora da zona dos ossos; dentro dela,
        // mistura apenas ossos lógicos, nunca segmentos internos de uma curva.
        const float boneScale = 1.f / std::max(1.f, total);
        const float neutralWeight = std::max(0.f, 1.f - total);
        float x = neutralWeight * p.x;
        float y = neutralWeight * p.y;

        for (size_t ci = 0; ci < curves.size(); ++ci) {
            const float weight = boneWeights[ci] * boneScale;
            if (weight <= 0.f) continue;
            const auto& match = matches[ci];
            const float cs = std::cos(match.angleDelta);
            const float sn = std::sin(match.angleDelta);
            const float dx = p.x - match.restX;
            const float dy = p.y - match.restY;
            const float mappedX = match.currentX + dx * cs - dy * sn;
            const float mappedY = match.currentY + dx * sn + dy * cs;
            x += weight * mappedX;
            y += weight * mappedY;
        }
        out[pi] = {x, y};
    }
    return true;
}

// Compatibilidade com a API antiga: sem metadados, todos os segmentos são retos.
inline bool pose(const std::vector<mesh::P>& rest, const std::vector<rig::World>& rp,
                 const std::vector<rig::World>& cp, std::vector<mesh::P>& out) {
    std::vector<rig::Bone> bones;
    bones.reserve(rp.size());
    for (const auto& w : rp) {
        rig::Bone b;
        b.id = w.id;
        b.len = std::hypot(w.x1 - w.x0, w.y1 - w.y0);
        bones.push_back(b);
    }
    return pose(rest, rp, cp, bones, {}, out);
}
} // namespace studio::skin
