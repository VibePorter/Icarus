#pragma once
#include <cstdint>

namespace cdc { class ScriptManager; }

// The record of a clock. Plain numbers, so this is the serialized layout everywhere.
struct ClockInit {
	uint8_t running; // 0, at first
	uint8_t pad1[3];
	float limit; // 4, in seconds
	uint8_t repeats; // 8
	uint8_t pad9[3];
};
static_assert(sizeof(ClockInit) == 12);

void RegisterScriptClocks(cdc::ScriptManager& manager);
