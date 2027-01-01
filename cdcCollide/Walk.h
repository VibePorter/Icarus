#pragma once
#include "Collide.h"

// Walks a player about: gravity, steps, slopes, crouching and jumping. No engine dependencies.
//
// The sizes, speeds, gravity and jump are those of the retail player. How they are put together is our
// own, as retail moves the player by scripts, animations and a general contact solver (0x4C51D0).
// Its body floats above the feet as well, here that is what it steps over.
namespace cdc {

constexpr float walkMetre = 316.056f;

// What the player walks on
struct WalkSpace {
	virtual ~WalkSpace() = default;
	virtual Vector move(const CollideBody& body, VectorArg from, VectorArg delta) = 0;
	virtual bool floor(VectorArg from, float depth, CollideHit& hit) = 0; // straight down
	virtual bool fits(const CollideBody& body, VectorArg at) = 0;
	// How far the ground has carried the feet since they were there, and that they stand here now
	virtual Vector carried(VectorArg feet, float seconds) { return {}; }
	virtual void stands(VectorArg feet, float depth) {}
};

struct WalkStance {
	CollideBody body;
	float clearance; // from the feet to the body, and the highest step
	float eyes; // above the feet
};

// Bodies from the object of the player, at 0x78C and 0x790. Standing, the eyes are those of the player's own head in
// the skeleton at rest. That is an assumption: the camera's bone (92) is at 521.5 in animation 222, which is below
// the eyes of shorter people. Crouched, they are where that bone is in animation 233. See docs/PLAYER.md
constexpr WalkStance walkStanding {{94.817f, 524.65f}, 104.29f, 591.f};
constexpr WalkStance walkCrouched {{94.817f, 192.79f}, 85.33f, 252.85f};

constexpr float walkGravity = 5.72443f * 30.f * 30.f; // 0xAA69B8, per frame of 1/30 s in retail
constexpr float walkJumpHeight = 347.661f; // GlobalPlayerInfo 0xC80, without augmentation
constexpr float walkSpeedCrouched = 790.14f; // object of the player, at 0x64, 0x74 and 0x78 (0x77E440)
constexpr float walkSpeed = 1580.28f;
constexpr float walkSpeedSprint = 1896.33f; // that this one is for sprinting is an assumption
// Assumptions
constexpr float walkAcceleration = 30.f * walkMetre;
constexpr float walkAccelerationAir = 10.f * walkMetre;
constexpr float walkMinNormal = 0.7f; // steeper floors do not hold, retail's solver has that limit too

struct WalkInput {
	Vector direction {}; // in the world. Its z is ignored, and lengths over one count as one
	bool sprint = false;
	bool crouch = false; // held
	bool jump = false; // pressed
};

class Walker {
public:
	Vector position {}; // of the feet
	Vector velocity {};
	bool grounded = false;
	bool crouched = false;

	void place(VectorArg feet);
	void update(WalkSpace& space, const WalkInput& input, float seconds);
	// Moves the feet over the ground to a place, or as far as the way is free and `most` allows. For cover
	void slide(WalkSpace& space, VectorArg to, float most);

	const WalkStance& stance() const { return crouched ? walkCrouched : walkStanding; }
	Vector eyes() const; // smooth on steps

private:
	void carry(WalkSpace& space, float seconds);
	void step(WalkSpace& space, const WalkInput& input, float seconds);
	bool escape(WalkSpace& space);
	bool stand(WalkSpace& space);
	void walk(WalkSpace& space, float seconds);
	void fall(WalkSpace& space, float seconds);

	float eyeOffset = 0.f; // fades
	Vector lastFloor {};
	bool hadFloor = false;
};

}
