#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include "cdcCollide/Collide.h"
#include "RagdollImpulse.h"

namespace cdc {
struct RagdollTerrainManifold {
    std::array<float,3> normal {};
    std::array<CollideContactPoint,5> points {};
    uint32_t count = 0;
    float pointWeight = 0.f;
};

// Retail 0x496DC0 groups up to 32 candidates by the first matching normal.
// 0x498740 reduces each group to the extremes on two tangent axes plus its
// deepest point. Retained points keep input order, including ties.
inline uint32_t ReduceRagdollTerrainContacts(std::span<const CollideContactPoint> input,
    std::span<RagdollTerrainManifold> output) {
    if (input.empty() || input.size() > 32 || output.size() < input.size()) return 0;
    std::array<std::array<uint32_t,32>,32> indices {};
    std::array<uint32_t,32> counts {};
    std::array<std::array<float,3>,32> normals {};
    uint32_t groups = 0;
    for (uint32_t i=0; i<input.size(); ++i) {
        const auto& point = input[i];
        for (size_t axis=0; axis<3; ++axis)
            if (!std::isfinite(point.position.vec128[axis]) || !std::isfinite(point.normal.vec128[axis])) return 0;
        if (!std::isfinite(point.separation)) return 0;
        const std::array<float,3> normal {point.normal.x,point.normal.y,point.normal.z};
        const float square = normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2];
        if (std::fabs(square-1.f) > .001f) return 0;
        uint32_t group = 0;
        for (; group<groups; ++group) {
            const float dot = normals[group][0]*normal[0]+normals[group][1]*normal[1]+normals[group][2]*normal[2];
            if (double(dot) > .949999988079071) break;
        }
        if (group == groups) normals[groups++] = normal;
        indices[group][counts[group]++] = i;
    }
    for (uint32_t group=0; group<groups; ++group) {
        auto& manifold = output[group];
        manifold = {};
        manifold.normal = normals[group];
        std::array<bool,32> selected {};
        if (counts[group] <= 5) {
            for (uint32_t i=0; i<counts[group]; ++i) selected[i] = true;
        } else {
            std::array<float,3> first {}, second {};
            if (!RagdollContactTangents(normals[group],first,second)) return 0;
            auto projection = [&](uint32_t i, const std::array<float,3>& axis) {
                const auto& p = input[indices[group][i]].position;
                return p.x*axis[0]+p.y*axis[1]+p.z*axis[2];
            };
            uint32_t lowA=0, highA=0, lowB=0, highB=0, deepest=0;
            float minA=projection(0,first), maxA=minA, minB=projection(0,second), maxB=minB;
            float separation=input[indices[group][0]].separation;
            for (uint32_t i=1; i<counts[group]; ++i) {
                const float a=projection(i,first), b=projection(i,second);
                if (a < minA) { minA=a; lowA=i; }
                if (a > maxA) { maxA=a; highA=i; }
                if (b < minB) { minB=b; lowB=i; }
                if (b > maxB) { maxB=b; highB=i; }
                if (input[indices[group][i]].separation < separation) {
                    separation=input[indices[group][i]].separation; deepest=i;
                }
            }
            for (uint32_t index : {lowA,highA,lowB,highB,deepest}) selected[index]=true;
        }
        for (uint32_t i=0; i<counts[group]; ++i)
            if (selected[i]) manifold.points[manifold.count++] = input[indices[group][i]];
        manifold.pointWeight = 1.f/float(manifold.count);
    }
    return groups;
}
}
