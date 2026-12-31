#pragma once
#include <vector>
#include "cdcMath/Math.h"

// Moves a person along a path and turns them. No engine dependencies.
//
// Retail plays animations for starting, turning on the spot and stopping, which move the person. Here
// they turn at a fixed rate, and walk at the speed of their walking animation.
class PathFollower {
public:
	static constexpr float turnRate = 3.5f; // radians per second, an assumption
	static constexpr float walkAngle = 1.f; // they turn on the spot if the way is further to the side

	cdc::Vector position {};
	float yaw = 0.f;

	static float YawTo(cdc::VectorArg direction, float otherwise); // people face -y at zero

	void Walk(std::vector<cdc::Vector> path, float speed); // units per second
	void Turn(float yaw); // on the spot, ends a path
	void Stop();
	void Update(float seconds, bool blocked); // someone who is in the way makes them wait

	bool IsBusy() const { return next < path.size() || turning; }
	bool IsWalking() const { return walking; } // as of the last update
	cdc::Vector Ahead() const; // direction to the next point, zero without

private:
	std::vector<cdc::Vector> path;
	size_t next = 0;
	float speed = 0.f, target = 0.f;
	bool turning = false, walking = false;

	float Face(float yaw, float seconds); // how far is left
};
