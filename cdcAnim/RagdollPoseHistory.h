#pragma once
#include <cmath>
#include <span>
#include <vector>
#include "cdcMath/Math.h"

namespace cdc {
// Owned animated world poses for the two-history inputs of 0x510360/0x510440.
// This is an Icarus lifetime adapter, not retail's matrix-buffer allocation.
class RagdollPoseHistory {
    std::vector<Matrix> current, previous;
    float pendingSeconds = 0.f, intervalSeconds = 0.f;
public:
    void Clear() { current.clear(); previous.clear(); pendingSeconds = intervalSeconds = 0.f; }
    void Advance(float seconds) {
        if (std::isfinite(seconds) && seconds > 0.f) {
            pendingSeconds += seconds;
            if (!std::isfinite(pendingSeconds)) Clear();
        }
    }
    bool Record(std::span<const Matrix> animated) {
        if (animated.empty() || animated.size() > 512) { Clear(); return false; }
        for (const Matrix& matrix : animated)
            for (const auto& row : matrix.m)
                for (float value : row)
                    if (!std::isfinite(value)) { Clear(); return false; }
        if (current.size() != animated.size()) {
            Clear();
            current.assign(animated.begin(),animated.end());
            return true;
        }
        if (pendingSeconds > 0.f) {
            previous = current;
            intervalSeconds = pendingSeconds;
        }
        // Rebuilding a pose twice without an update must not invent a zero-time
        // previous sample; replace the current sample at the same timestamp.
        current.assign(animated.begin(),animated.end());
        pendingSeconds = 0.f;
        return true;
    }
    std::span<const Matrix> Current() const { return current; }
    std::span<const Matrix> Previous() const { return previous; }
    float IntervalSeconds() const { return intervalSeconds; }
    bool HasPrevious() const { return !current.empty() && current.size() == previous.size() && intervalSeconds > 0.f; }
};
}
