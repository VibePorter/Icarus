#pragma once
#include <cstdint>

class Instance;

namespace cdc {

// Sends a trigger to the animation graph of an instance and says whether the graph took a
// transition. This is native 4 of the script class `instance`, 0x4D58D0: false without an instance
// or a graph, and only the low 16 bits of the number count.
bool ANIM_TriggerTransition(Instance *instance, int32_t trigger);

}
