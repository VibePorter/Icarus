#pragma once
#include <cstdint>

namespace dtp {

struct FragmentNode {
	uint32_t extIndex;

	uint32_t dword04;
	uint32_t m_loopMode; //8
	float m_playspeed; // C
	const int16_t *m_loopTriggers; // 10
	const int16_t *m_endTriggers; // 14
	uint32_t m_loopTriggerCount; // 18
	uint32_t m_endTriggerCount; // 1C
	uint32_t m_playFXMode; // 20
	uint32_t m_triggerTransitionMode; // 24
	uint32_t dynamicMode; // 28, of DynamicFragment: 1 to hold the current pose, else the game chooses
	uint32_t dynamicSlot; // 2C, what the game chooses by
};

static_assert(sizeof(void*) != 4 || sizeof(FragmentNode) == 0x30);

}
