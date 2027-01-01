#pragma once

// How the arms move while the player walks, for the picture only. This part knows only speeds and times,
// WeaponModel.cpp shows it.
class ArmsMovement {
public:
	enum Pose { Stand, Walk, Run, Sprint, Air, Land, numPoses };
	struct Lengths { float walk = 0.f, run = 0.f, sprint = 0.f, land = 0.f; }; // seconds
	struct Player {
		float speed = 0.f; // on the ground
		bool sprints = false, grounded = true, crouched = false;
	};

	// `busy` when the hands have something to do, then they do not swing as in a sprint
	void Update(const Lengths& lengths, const Player& player, bool busy, float seconds);
	void Reset() { *this = {}; }

	float Weight(Pose pose) const { return weights[pose]; } // together 1
	float Step() const { return step; } // 0 to 1, common to walking, running and sprinting
	float AirSeconds() const { return airTime; }
	float LandSeconds() const { return landTime; }

private:
	float weights[numPoses] {1.f};
	float step = 0.f, airTime = 0.f, landTime = 0.f;
	bool lands = false;
};
