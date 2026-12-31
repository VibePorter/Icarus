#include <algorithm>
#include <cmath>
#include "PathFollower.h"

using cdc::Vector;
using cdc::VectorArg;

namespace {
constexpr float pi = 3.14159265f;
}

float PathFollower::YawTo(VectorArg direction, float otherwise) {
	return std::hypot(direction.x, direction.y) > 1.f ? std::atan2(direction.x, -direction.y) : otherwise;
}

void PathFollower::Walk(std::vector<Vector> points, float unitsPerSecond) {
	Stop();
	path = std::move(points);
	speed = unitsPerSecond;
}

void PathFollower::Turn(float to) {
	Stop();
	target = to;
	turning = true;
}

void PathFollower::Stop() {
	path.clear();
	next = 0;
	turning = walking = false;
}

Vector PathFollower::Ahead() const {
	for (size_t i = next; i < path.size(); i++) {
		const Vector to {path[i].x - position.x, path[i].y - position.y, 0.f, 0.f};
		const float length = std::hypot(to.x, to.y);
		if (length > 1.f)
			return {to.x / length, to.y / length, 0.f, 0.f};
	}
	return {};
}

float PathFollower::Face(float to, float seconds) {
	const float left = std::remainder(to - yaw, 2.f * pi);
	const float step = std::clamp(left, -turnRate * seconds, turnRate * seconds);
	yaw = std::remainder(yaw + step, 2.f * pi);
	return std::fabs(left - step);
}

void PathFollower::Update(float seconds, bool blocked) {
	walking = false;
	if (!(seconds > 0.f))
		return;
	if (turning) {
		turning = Face(target, seconds) > 0.001f;
		return;
	}
	if (next >= path.size())
		return;
	const Vector ahead = Ahead();
	const float left = Face(YawTo({ahead.x * 2.f, ahead.y * 2.f, 0.f, 0.f}, yaw), seconds);
	if (blocked || left > walkAngle)
		return;
	walking = true;
	for (float way = speed * seconds; next < path.size();) {
		const Vector& to = path[next];
		const float x = to.x - position.x, y = to.y - position.y, z = to.z - position.z;
		const float length = std::sqrt(x * x + y * y + z * z);
		if (length > way) {
			const float part = way / length;
			position = {position.x + x * part, position.y + y * part, position.z + z * part, 0.f};
			return;
		}
		position = {to.x, to.y, to.z, 0.f};
		way -= length;
		next++;
	}
	walking = false; // arrived
}
