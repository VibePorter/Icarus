#pragma once
#include <cstdint>
#include <optional>
#include "cdcMath/Math.h"
#include "PackedVector.h"

// How lights change over time. Every light of a level can have an animation of its color and one of its
// rotation, and scripts can start, stop and replace them.

namespace dtp {

struct LightColors {
	struct Key {
		float time; // 0 to 1
		float scale; // of the size
		PackedBytesAndScale color; // the color of the light is multiplied with it
	};
	float seconds;
	uint32_t numKeys;
	const Key *keys;
};

struct LightRotations {
	struct Key {
		float time;
		float degrees; // further than the key before
		float axis[3];
	};
	float seconds;
	uint32_t numKeys;
	const Key *keys;
};

static_assert(sizeof(LightColors::Key) == 0x10 && sizeof(LightRotations::Key) == 0x14);

struct LightPlayback {
	enum : uint32_t { KeyBefore = 1, NextKey = 2 }; // otherwise it goes from one to the other
	uint8_t byte0;
	uint8_t loops;
	uint8_t gap2[2];
	uint32_t blend;
	float speed;
	uint8_t offsetIsFraction; // of the length, otherwise it is in seconds
	uint8_t gapD[3];
	float offset;
};

// The same for a light, for what a script gives to a light and for what it gives to a group of them
struct LightAnimations {
	LightPlayback color;
	LightPlayback rotation; // 14
	uint32_t colors; // 28, id of LightColors or 0
	uint32_t rotations; // 2C, id of LightRotations or 0
};

static_assert(sizeof(LightPlayback) == 0x14 && sizeof(LightAnimations) == 0x30);

}

struct LightColor {
	float color[4] {1.f, 1.f, 1.f, 1.f};
	float scale = 1.f;
	bool IsDark() const; // such a light is not drawn
};

// Milliseconds since the animation started, without its offset and before it is repeated
LightColor LIGHT_Color(const dtp::LightColors&, const dtp::LightPlayback&, float milliseconds);
cdc::Quat LIGHT_Rotation(const dtp::LightRotations&, const dtp::LightPlayback&, float milliseconds);
cdc::Matrix LIGHT_Matrix(const cdc::Quat&);

// What scripts can do with a light. The numbers are those of the functions
enum class LightCommand { StartColor, StopColor, ReplaceColor, StartRotation, StopRotation, ReplaceRotation };

struct LightState {
	struct Part {
		bool enabled = true;
		float start = 0.f; // on the clock of the game, in milliseconds
		std::optional<dtp::LightPlayback> playback; // instead of the light's own
		uint32_t animation = 0; // the same, or 0
	};
	Part color, rotation;

	void Do(LightCommand, const dtp::LightAnimations *animations, float now);
};

// Changes a light, if there is one with this id. `animations` is only needed for replacing them
void LIGHT_Do(uint32_t instance, LightCommand command, const dtp::LightAnimations *animations = nullptr);
