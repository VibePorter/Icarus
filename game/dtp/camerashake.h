#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// A .camshake file: how the camera moves after a shot, a hit and so on. Without pointers, so it is the same in
// all builds. What the pads hold was not looked at.
struct CameraShake {
	struct Channel {
		uint8_t samples[128]; // over the whole time, 0 to 255, 127 is rest
		float amplitude; // 80, centimeters or degrees
		float random[2]; // 84, down and up, added to the amplitude
		uint8_t randomRings[7]; // 8C, how often each part of that range is chosen
		uint8_t pad93;
		float period; // 94, seconds, for waves
	};
	enum : uint32_t { Waves = 0 }; // the samples are the size of a wave then, not the way itself

	uint32_t kind; // 0
	Channel right, down, forward; // 4, the camera itself
	Channel angles[4]; // 1CC, about the axes in the order z, x, y, and one more
	float seconds; // 42C, if who starts it gives no other
	float radius; // 430
	uint8_t fades; // 434, with the distance to where it happens
	uint8_t falloff[64]; // 435
	uint8_t pad475[4];
	uint8_t repeats; // 479
	uint8_t pad47A[2];
	float fadeIn; // 47C, seconds
	int32_t maxCount; // 480, at the same time, 0 = no limit of its own
	uint8_t keepsOld; // 484, instead of starting again
	uint8_t pad485[3];
};

static_assert(sizeof(CameraShake::Channel) == 0x98 && offsetof(CameraShake, seconds) == 0x42C);
static_assert(offsetof(CameraShake, fadeIn) == 0x47C && sizeof(CameraShake) == 0x488);

}
