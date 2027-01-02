#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <cstdint>
#include "RagdollImpulse.h"

namespace cdc {
// Retail 0x510300 sums bind translations from the requested bone to the root,
// without rotating them. Preserve child-to-root addition order for float rounding.
// This startup boundary rejects missing parents/cycles and keeps output unchanged.
inline bool AccumulateRagdollBindTranslations(std::span<const std::array<float,3>> translations,
    std::span<const int32_t> parents, std::span<std::array<float,3>> out) {
    if (translations.empty() || translations.size() > 512 || parents.size() != translations.size() ||
        out.size() < translations.size()) return false;
    std::array<std::array<float,3>,512> summed {};
    for (std::size_t bone=0; bone<translations.size(); ++bone) {
        int32_t ancestor = static_cast<int32_t>(bone);
        std::size_t depth = 0;
        while (ancestor >= 0) {
            if (std::size_t(ancestor) >= translations.size() || ++depth > translations.size()) return false;
            for (std::size_t axis=0; axis<3; ++axis) {
                if (!std::isfinite(translations[ancestor][axis])) return false;
                summed[bone][axis] += translations[ancestor][axis];
                if (!std::isfinite(summed[bone][axis])) return false;
            }
            ancestor = parents[ancestor];
            if (ancestor < -1) return false;
        }
    }
    std::copy_n(summed.begin(),translations.size(),out.begin());
    return true;
}

// Retail 0x5107B0 constructs a shape-local frame independently of body pose.
// Capsules align local z with the endpoint direction; boxes align local x and
// construct the other axes around model-space y. Reject singular box frames
// instead of silently inventing an alternative axis at the portable boundary.
inline bool RagdollShapeOrientation(bool box, const std::array<float,3>& direction,
    std::array<float,4>& orientation) {
    float square = 0.f;
    for (float value : direction) {
        if (!std::isfinite(value)) return false;
        square += value*value;
    }
    if (!std::isfinite(square)) return false;
    if (square <= 0.f) {
        if (box) return false;
        orientation = {0,0,0,1}; // 0x4CF900 zero-vector branch
        return true;
    }
    const float reciprocal = 1.f/std::sqrt(square);
    const std::array<float,3> axis {direction[0]*reciprocal,direction[1]*reciprocal,direction[2]*reciprocal};
    if (!box) {
        std::array<float,4> q {-axis[1]*.5f,axis[0]*.5f,0.f,(1.f+axis[2])*.5f};
        constexpr float small = 6.103515625e-5f;
        if (std::fabs(q[0]) < small && std::fabs(q[1]) < small && std::fabs(q[3]) < small)
            q = {1,0,0,0}; // 0x4CF900 antiparallel branch for source (0,0,1)
        else {
            const float norm = std::sqrt(q[0]*q[0]+q[1]*q[1]+q[3]*q[3]);
            for (float& value : q) value /= norm;
        }
        orientation = q;
        return true;
    }
    std::array<float,3> third {-axis[2],0.f,axis[0]}; // cross(axis, model y)
    const float norm = std::sqrt(third[0]*third[0]+third[2]*third[2]);
    if (!std::isfinite(norm) || norm <= 0.f) return false;
    for (float& value : third) value /= norm;
    const std::array<float,3> second {third[1]*axis[2]-third[2]*axis[1],
        third[2]*axis[0]-third[0]*axis[2],third[0]*axis[1]-third[1]*axis[0]};
    orientation = RagdollQuaternionFromRows({axis[0],axis[1],axis[2],
        second[0],second[1],second[2],third[0],third[1],third[2]});
    return true;
}

struct RagdollBodyPlacement {
    std::array<float,3> centerOffset {}; // bind-space animation-to-body offset
    RagdollImpulseBody body;
};

// Retail 0x5112A0 (0x51171F..0x51174A, 0x511889..0x511902), then 0x510100.
// restStart/restEnd include their authored endpoint offsets and are obtained
// from summed bind translations, not from animated endpoint world matrices.
// startOffset is the original authored offset before adding restStart's bind sum.
inline bool PlaceRagdollBody(const std::array<float,3>& restStart,
    const std::array<float,3>& restEnd, const std::array<float,3>& startOffset,
    const std::array<float,3>& boneWorldPosition, const std::array<float,4>& boneWorldOrientation,
    RagdollBodyPlacement& out) {
    RagdollBodyPlacement placed;
    float norm = 0.f;
    for (float value : boneWorldOrientation) {
        if (!std::isfinite(value)) return false;
        norm += value*value;
    }
    if (!std::isfinite(norm) || std::fabs(norm-1.f) > .001f) return false;
    for (std::size_t axis=0; axis<3; ++axis) {
        if (!std::isfinite(restStart[axis]) || !std::isfinite(restEnd[axis]) ||
            !std::isfinite(startOffset[axis]) || !std::isfinite(boneWorldPosition[axis])) return false;
        placed.centerOffset[axis] = (restEnd[axis]-restStart[axis])*.5f+startOffset[axis];
    }
    placed.body.orientation = boneWorldOrientation;
    const auto offset = RotateRagdollVector(boneWorldOrientation,placed.centerOffset);
    for (std::size_t axis=0; axis<3; ++axis) {
        placed.body.position[axis] = boneWorldPosition[axis]+offset[axis];
        if (!std::isfinite(placed.body.position[axis])) return false;
    }
    out = placed;
    return true;
}

// Retail 0x510360: average endpoint translation velocities from the current
// and preceding animated world matrices. Time is measured seconds; result is
// distance per retail physics unit (1/30 second), not distance per second.
// Endpoint offsets do not enter this calculation. Missing history returns zero.
inline std::array<float,3> RagdollInitialLinearVelocity(
    const std::array<float,3>& startNow, const std::array<float,3>& endNow,
    const std::array<float,3>& startBefore, const std::array<float,3>& endBefore,
    float seconds, bool hasHistory = true) {
    if (!hasHistory || !std::isfinite(seconds) || seconds <= 0.f) return {};
    const float time = static_cast<float>(double(seconds)*30.0);
    if (!std::isfinite(time) || time <= 0.f) return {};
    std::array<float,3> velocity {};
    for (std::size_t axis=0; axis<3; ++axis) {
        if (!std::isfinite(startNow[axis]) || !std::isfinite(endNow[axis]) ||
            !std::isfinite(startBefore[axis]) || !std::isfinite(endBefore[axis])) return {};
        velocity[axis] = ((startNow[axis]-startBefore[axis])/time +
                          (endNow[axis]-endBefore[axis])/time)*.5f;
        if (!std::isfinite(velocity[axis])) return {};
    }
    return velocity;
}
// Retail 0x510440, distinct endpoint branch: omega = r x dr/dt / |r|^2,
// with r averaged between the two animated poses. It cannot infer axial twist.
inline std::array<float,3> RagdollInitialEndpointAngularVelocity(
    const std::array<float,3>& startNow, const std::array<float,3>& endNow,
    const std::array<float,3>& startBefore, const std::array<float,3>& endBefore,
    float seconds, bool hasHistory = true) {
    if (!hasHistory || !std::isfinite(seconds) || seconds <= 0.f) return {};
    const float time = static_cast<float>(double(seconds)*30.0);
    if (!std::isfinite(time) || time <= 0.f) return {};
    std::array<float,3> radius {}, change {};
    for (std::size_t axis=0; axis<3; ++axis) {
        if (!std::isfinite(startNow[axis]) || !std::isfinite(endNow[axis]) ||
            !std::isfinite(startBefore[axis]) || !std::isfinite(endBefore[axis])) return {};
        const float now = endNow[axis]-(startNow[axis]+endNow[axis])*.5f;
        const float before = endBefore[axis]-(startBefore[axis]+endBefore[axis])*.5f;
        radius[axis] = (now+before)*.5f;
        change[axis] = (now-before)/time;
    }
    constexpr float small = 6.103515625e-5f; // 0x4CD420, strict per-component test
    if (std::fabs(radius[0]) < small && std::fabs(radius[1]) < small &&
        std::fabs(radius[2]) < small) return {};
    const float square = radius[0]*radius[0]+radius[1]*radius[1]+radius[2]*radius[2];
    const std::array<float,3> result {
        (radius[1]*change[2]-radius[2]*change[1])/square,
        (radius[2]*change[0]-radius[0]*change[2])/square,
        (radius[0]*change[1]-radius[1]*change[0])/square
    };
    for (float value : result) if (!std::isfinite(value)) return {};
    return result;
}

// Retail 0x510440, same-bone branch: rotation vector of qNow * inverse(qBefore).
// Unlike its endpoint branch, retail does not divide this result by timestep.
// Inputs are normalized world quaternions obtained through 0x4CF610.
inline std::array<float,3> RagdollInitialBoneAngularVelocity(
    const std::array<float,4>& now, const std::array<float,4>& before, bool hasHistory = true) {
    if (!hasHistory) return {};
    float norm = 0.f;
    for (std::size_t i=0; i<4; ++i) {
        if (!std::isfinite(now[i]) || !std::isfinite(before[i])) return {};
        norm += before[i]*before[i];
    }
    if (!std::isfinite(norm) || norm <= 0.f) return {};
    const std::array<float,4> inverse {-before[0]/norm,-before[1]/norm,-before[2]/norm,before[3]/norm};
    std::array<float,4> relative {
        (inverse[2]*now[1]+now[0]*inverse[3]+now[3]*inverse[0])-inverse[1]*now[2],
        (inverse[0]*now[2]+inverse[1]*now[3]+inverse[3]*now[1])-inverse[2]*now[0],
        (inverse[1]*now[0]+inverse[2]*now[3]+inverse[3]*now[2])-inverse[0]*now[1],
        inverse[3]*now[3]-(inverse[1]*now[1]+inverse[0]*now[0]+now[2]*inverse[2])
    };
    if (relative[3] < 0.f) for (float& value : relative) value = -value;
    const float angle = std::acos(std::clamp(relative[3],-1.f,1.f)); // 0x465F20
    const float sine = std::sin(angle);
    if (sine <= 0.f) return {};
    const float scale = (angle+angle)/sine; // 0x4CEAC0
    const std::array<float,3> result {scale*relative[0],scale*relative[1],scale*relative[2]};
    for (float value : result) if (!std::isfinite(value)) return {};
    return result;
}

}
