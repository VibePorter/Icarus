#pragma once

#include <cstdint>

namespace dtp { struct TransitionCondition; }

// A character has no AI here. In retail its AI starts in state 0, or 2 or 9 if its data says so
// (0x637FD0), which is not read yet.
constexpr uint32_t actorAiState = 0;

// The conditions of animation graphs that the game answers, see cdcAnim/AnimGraph.h
int AnimConditionOfActor(const dtp::TransitionCondition& condition);
