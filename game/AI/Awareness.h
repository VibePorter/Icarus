#pragma once
#include <array>
#include <cstdint>
#include "cdcMath/Math.h"

namespace dtp { struct NpcSettings; }

// What a hostile person sees, when they notice it, and how alarmed they are. No engine dependencies.
// See docs/ENEMIES.md for what comes from retail.

// What the eyes cover, 0x648CC0: a pyramid without its tip. Serialized layout
struct SightShape {
	float range;
	float nearWidth, nearUp, nearDown; // at the eyes
	float farWidth, farUp, farDown; // at the end

	// `eye` is the matrix of a bone that looks along -y and has z upwards
	bool Contains(const cdc::Matrix& eye, cdc::VectorArg point) const;
};
static_assert(sizeof(SightShape) == 0x1C);

struct SightData {
	int32_t eyeBone = -1; // none if there is no data
	SightShape calm {}, searching {}, hostile {}; // in the order of the data
};

// How far the steps of the player are heard, 0x781E50 and 0x461820
struct StepNoise {
	static constexpr uint32_t points = 32;
	uint8_t curve[points] {}; // of 255, over the speed
	float speed = 0.f; // at the end of the curve
	float radius = 0.f; // of 255. None if there is no data

	float Radius(float speed) const;
};

// Retail only has numbers for these, the names are ours
enum class AiState : uint8_t { Calm = 0, Suspicious = 1, Alert = 2, Hostile = 3, LostTarget = 4, CalmedDown = 5 };
const char *AiStateName(AiState state);

class Awareness {
public:
	static constexpr float interval = 0.5f; // between two looks, 0x64E130
	// Not from retail, where memories with times of their own decide
	static constexpr float forgetTarget = 5.f, calmDown = 20.f;

	AiState state = AiState::Calm;
	cdc::Vector lastSeen {}; // of the target, if `knowsPlace`
	bool knowsPlace = false;

	const SightShape& Shape(const SightData& sight) const; // 0x648310
	// True if it is time to look, which needs lines through the world
	bool Wait(float seconds);
	// The result of that look. True if the state changed
	bool Look(bool sees, cdc::VectorArg target, float distance, const dtp::NpcSettings& settings);

	// Something was heard there. True if the state changed
	bool Heard(cdc::VectorArg from);
	// Somebody was hurt from there, so there is no doubt. True if the state changed
	bool Attacked(cdc::VectorArg from);

private:
	bool looked = false; // the first time at once
	float waited = 0.f, elapsed = 0.f;
	float counter = 0.f; // of the stage they are in
	float unseen = 0.f;
	bool disturbed = false, threat = false;

	void Notice(float distance, const dtp::NpcSettings& settings);
	AiState Next() const;
};
