#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace cdc {
struct RagdollStepState {
    float quietTime = 0.f;
    bool halfSteps = false;
};
struct RagdollStepBatch {
    std::array<float,2> duration {};
    std::array<bool,2> preserveForces {};
    uint32_t count = 0;
};

// Retail MultibodyClient::vf7, 0x4C7EF0. Input and output are retail
// physics time units, not seconds. The caller must supply the time conversion.
// This state belongs to the physics world, not to each ragdoll independently.
inline RagdollStepBatch PrepareRagdollSteps(RagdollStepState& state, float time) {
    if (!std::isfinite(time) || time < 0.f) return {};
    if (time > 1.1538461446762085f) {
        state.quietTime = 0.f;
        state.halfSteps = true;
    } else {
        state.quietTime = std::min(state.quietTime+time,90.f);
        if (state.halfSteps && state.quietTime == 90.f) state.halfSteps = false;
    }
    float duration = std::min(time,2.f);
    RagdollStepBatch batch;
    if (state.halfSteps) {
        duration *= .5f;
        batch.duration[0] = duration;
        batch.preserveForces[0] = true;
        batch.count = 1;
    }
    batch.duration[batch.count] = duration;
    batch.preserveForces[batch.count] = false;
    ++batch.count;
    return batch;
}
// Retail frame update 0x631416..0x631458 converts measured seconds to
// 30-based physics units and clamps before calling MultibodyClient::vf7.
inline RagdollStepBatch PrepareRagdollStepsFromSeconds(RagdollStepState& state, float seconds) {
    if (!std::isfinite(seconds) || seconds < 0.f) return {};
    // Retail multiplies by a double 30.0 then stores a float before clamping.
    const float time = static_cast<float>(double(seconds)*30.0);
    return PrepareRagdollSteps(state,std::min(time,2.f));
}

}
