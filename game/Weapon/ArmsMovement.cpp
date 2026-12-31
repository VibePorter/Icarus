#include <algorithm>
#include <cmath>
#include "ArmsMovement.h"
#include "cdcCollide/Walk.h"

// Assumptions, in retail the graphs of the player decide
static constexpr float blendSeconds = 0.15f; // from one pose to another
static constexpr float minAirSeconds = 0.2f; // less is a step or an edge, and does not land

void ArmsMovement::Update(const Lengths& lengths, const Player& player, bool busy, float seconds) {
	float wanted[numPoses] {};
	if (!player.grounded) {
		airTime += seconds;
		lands = false;
	} else if (airTime > 0.f) {
		lands = airTime >= minAirSeconds;
		airTime = landTime = 0.f;
	} else if (lands) {
		landTime += seconds;
	}
	lands = lands && landTime < lengths.land;

	if (!player.grounded && airTime >= minAirSeconds) {
		wanted[Air] = 1.f;
	} else if (lands) {
		wanted[Land] = 1.f;
	} else {
		// Walking belongs to the speed of a crouched player, the slowest there is
		const float speed = std::max(player.speed, 0.f);
		if (speed < cdc::walkSpeedCrouched) {
			wanted[Walk] = speed / cdc::walkSpeedCrouched;
			wanted[Stand] = 1.f - wanted[Walk];
		} else if (player.sprints && !busy && speed > cdc::walkSpeed) {
			wanted[Sprint] = std::min((speed - cdc::walkSpeed) / (cdc::walkSpeedSprint - cdc::walkSpeed), 1.f);
			wanted[Run] = 1.f - wanted[Sprint];
		} else {
			wanted[Run] = std::min((speed - cdc::walkSpeedCrouched) / (cdc::walkSpeed - cdc::walkSpeedCrouched), 1.f);
			wanted[Walk] = 1.f - wanted[Run];
		}
	}
	// All of them by the same part of the way, so that they stay 1 together
	const float part = std::clamp(seconds / blendSeconds, 0.f, 1.f);
	for (int i = 0; i < numPoses; i++)
		weights[i] += (wanted[i] - weights[i]) * part;

	const float moving = weights[Walk] + weights[Run] + weights[Sprint];
	const float length = weights[Walk] * lengths.walk + weights[Run] * lengths.run + weights[Sprint] * lengths.sprint;
	if (moving < 0.01f)
		step = 0.f;
	else if (length > 0.f)
		step = std::fmod(step + seconds * moving / length, 1.f);
}
