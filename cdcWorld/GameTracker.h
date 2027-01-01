#pragma once
#include <cstdint>

struct GameTracker {
	float seconds = 0.f; // that this frame takes in the game. Retail has a clock object for it
	double clock = 0.; // seconds of the game so far, without pauses

	void Advance(float elapsed) { seconds = elapsed; clock += elapsed; }
	float Milliseconds() const { return float(uint32_t(clock * 1000.)); } // 0x1C7C070
	// TODO
};

extern GameTracker gameTrackerX;
