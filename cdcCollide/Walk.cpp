#include <algorithm>
#include <cmath>
#include "Walk.h"

namespace cdc {
namespace {

constexpr float longestStep = 1.f / 60.f;
constexpr float fastestFall = 60.f * walkMetre;
constexpr float deepestFall = 100.f * walkMetre;

Vector up(VectorArg v, float z) { return {v.x, v.y, v.z + z, 0.f}; }

void approach(Vector& velocity, float x, float y, float most) {
	const float dx = x - velocity.x, dy = y - velocity.y, distance = std::sqrt(dx * dx + dy * dy);
	const float part = distance > most ? most / distance : 1.f;
	velocity.x += dx * part;
	velocity.y += dy * part;
}

// What is in the way slows down, but nothing speeds up
void slow(Vector& velocity, VectorArg from, VectorArg to, float seconds) {
	const float x = (to.x - from.x) / seconds, y = (to.y - from.y) / seconds;
	if (x * x + y * y < velocity.x * velocity.x + velocity.y * velocity.y) {
		velocity.x = x;
		velocity.y = y;
	}
}

}

void Walker::place(VectorArg feet) {
	position = {feet.x, feet.y, feet.z, 0.f};
	velocity = {};
	grounded = crouched = hadFloor = false;
	eyeOffset = 0.f;
}

Vector Walker::eyes() const { return up(position, stance().eyes + eyeOffset); }

void Walker::update(WalkSpace& space, const WalkInput& input, float seconds) {
	if (!(seconds > 0.f) || !std::isfinite(seconds))
		return;
	seconds = std::min(seconds, 0.25f);
	if (grounded)
		carry(space, seconds);
	const int steps = std::max(1, int(std::ceil(seconds / longestStep - 1e-3f)));
	WalkInput now = input;
	for (int i = 0; i < steps; i++) {
		step(space, now, seconds / float(steps));
		now.jump = false;
	}
	if (grounded)
		space.stands(position, stance().clearance);
}

// With what it stands on, before it walks (0x782F40). Retail moves the player there and lets its solver
// push it out of walls.
void Walker::carry(WalkSpace& space, float seconds) {
	const Vector way = space.carried(position, seconds);
	if (!(way.x || way.y || way.z) || !std::isfinite(way.x + way.y + way.z))
		return;
	const WalkStance& s = stance();
	const Vector from = up(position, s.clearance), to {from.x + way.x, from.y + way.y, from.z + way.z, 0.f};
	position = up(space.fits(s.body, to) ? to : space.move(s.body, from, way), -s.clearance);
}

void Walker::slide(WalkSpace& space, VectorArg to, float most) {
	const float x = to.x - position.x, y = to.y - position.y, distance = std::sqrt(x * x + y * y);
	if (!grounded || !(distance > 0.f) || !std::isfinite(distance) || !(most > 0.f))
		return;
	const float part = std::min(1.f, most / distance);
	const Vector from = up(position, stance().clearance);
	position = up(space.move(stance().body, from, {x * part, y * part, 0.f, 0.f}), -stance().clearance);
}

bool Walker::stand(WalkSpace& space) {
	if (crouched && space.fits(walkStanding.body, up(position, walkStanding.clearance))) {
		crouched = false;
		eyeOffset += walkCrouched.eyes - walkStanding.eyes;
	}
	return !crouched;
}

// A body that is stuck because something came down on it, or because it landed below something, crouches.
// Our own way out, as retail's bodies are pushed out by its solver.
bool Walker::escape(WalkSpace& space) {
	if (crouched || space.fits(walkStanding.body, up(position, walkStanding.clearance)) ||
		!space.fits(walkCrouched.body, up(position, walkCrouched.clearance)))
		return false;
	crouched = true;
	eyeOffset += walkStanding.eyes - walkCrouched.eyes;
	return true;
}

void Walker::step(WalkSpace& space, const WalkInput& input, float seconds) {
	eyeOffset *= std::exp(-12.f * seconds);
	if (input.crouch && !input.jump && !crouched) {
		crouched = true;
		eyeOffset += walkStanding.eyes - walkCrouched.eyes;
	} else if (!input.crouch || input.jump) {
		stand(space);
	}

	float x = input.direction.x, y = input.direction.y;
	const float length = std::sqrt(x * x + y * y);
	if (!std::isfinite(length))
		x = y = 0.f;
	const float speed = (crouched ? walkSpeedCrouched : input.sprint ? walkSpeedSprint : walkSpeed) / std::max(length, 1.f);
	approach(velocity, x * speed, y * speed, (grounded ? walkAcceleration : walkAccelerationAir) * seconds);

	if (grounded && input.jump && !crouched) {
		velocity.z = std::sqrt(2.f * walkGravity * walkJumpHeight);
		grounded = false;
	}
	if (grounded)
		walk(space, seconds);
	else
		fall(space, seconds);

	if (grounded) {
		lastFloor = position;
		hadFloor = true;
	} else if (hadFloor && position.z < lastFloor.z - deepestFall) {
		// Out of the level. Retail would have killed the player on the way
		const Vector back = lastFloor;
		place(back);
	}
}

void Walker::walk(WalkSpace& space, float seconds) {
	const WalkStance& s = stance();
	const Vector from = up(position, s.clearance);
	Vector way {velocity.x * seconds, velocity.y * seconds, 0.f, 0.f};
	Vector to {};
	CollideHit hit;
	bool found = false, free = false;
	float height = 0.f;
	for (int attempt = 0; attempt < 2 && !free; attempt++) {
		to = space.move(s.body, from, way);
		// From inside of the body, which is known to be free, to the lowest step down
		const Vector top = up(to, s.body.radius);
		const float depth = top.z - (position.z - s.clearance);
		hit = {};
		found = depth > 0.f && space.floor(top, depth, hit);
		height = top.z - depth * hit.fraction;
		free = !found || height <= position.z || (hit.normal.z >= walkMinNormal && height <= position.z + s.clearance);
		if (!free) { // along the foot of the slope, not up
			const float square = hit.normal.x * hit.normal.x + hit.normal.y * hit.normal.y;
			const float into = way.x * hit.normal.x + way.y * hit.normal.y;
			if (hit.normal.z >= walkMinNormal || !(square > 0.f) || into >= 0.f)
				break;
			way.x -= hit.normal.x * into / square;
			way.y -= hit.normal.y * into / square;
		}
	}
	if (free && found && hit.normal.z >= walkMinNormal) {
		const float rise = height + s.clearance - to.z;
		const Vector end = space.move(s.body, to, {0.f, 0.f, rise, 0.f});
		if (end.z < height + s.clearance - 0.05f * s.body.radius) {
			free = false; // the ceiling is too low
		} else {
			const Vector feet {to.x, to.y, height, 0.f};
			slow(velocity, position, feet, seconds);
			eyeOffset += position.z - height;
			position = feet;
			velocity.z = 0.f;
			return;
		}
	}
	if (!free) {
		escape(space);
		velocity = {};
		return;
	}
	// Over an edge, or on something steep
	slow(velocity, from, to, seconds);
	velocity.z = 0.f;
	position = {to.x, to.y, position.z, 0.f};
	grounded = false;
}

void Walker::fall(WalkSpace& space, float seconds) {
	const WalkStance& s = stance();
	const Vector from = up(position, s.clearance);
	const float before = velocity.z;
	velocity.z = std::max(velocity.z - walkGravity * seconds, -fastestFall);
	const float rise = (before + velocity.z) * 0.5f * seconds;
	const Vector to = space.move(s.body, from, {velocity.x * seconds, velocity.y * seconds, rise, 0.f});
	slow(velocity, from, to, seconds);
	if (rise > 0.f && to.z - from.z < rise * 0.5f) // the head hits something
		velocity.z = 0.f;
	position = up(to, -s.clearance);
	if (velocity.z > 0.f)
		return;

	CollideHit hit;
	const Vector top = up(to, s.body.radius);
	const float depth = s.body.radius + s.clearance;
	if (space.floor(top, depth, hit)) {
		const float height = top.z - depth * hit.fraction;
		if (hit.normal.z >= walkMinNormal) {
			eyeOffset += position.z - height;
			position.z = height;
			velocity.z = 0.f;
			grounded = true;
			if (height > to.z - s.clearance) // up to that, the body has gone down freely
				escape(space);
			return;
		}
		// Too steep, so it slides down
		position.z = height;
		const float into = velocity.x * hit.normal.x + velocity.y * hit.normal.y + velocity.z * hit.normal.z;
		if (into < 0.f) {
			velocity.x -= hit.normal.x * into;
			velocity.y -= hit.normal.y * into;
			velocity.z = std::min(velocity.z - hit.normal.z * into, 0.f);
		}
	} else if (rise < 0.f && to.z - from.z > rise * 0.1f) {
		// The body rests on something the feet are not over, an edge or a gap
		velocity.z = 0.f;
		grounded = true;
	}
}

}
