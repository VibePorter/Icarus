#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include "RagdollImpulse.h"

// The joints of a ragdoll: what holds two bodies together, and how far and how easily they turn.
// Retail has more types of them (0x509410), ragdolls use four.
namespace cdc {

using RagdollVector = std::array<float, 3>;

inline RagdollVector RagdollCross(const RagdollVector& a, const RagdollVector& b) {
	return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
}
inline float RagdollDot(const RagdollVector& a, const RagdollVector& b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
inline bool RagdollTiny(const RagdollVector& v) { // 0x4CD420
	constexpr float small = 6.103515625e-5f;
	return std::fabs(v[0]) < small && std::fabs(v[1]) < small && std::fabs(v[2]) < small;
}
inline bool RagdollNormalize(RagdollVector& v) {
	const float length = std::sqrt(RagdollDot(v, v));
	if (!std::isfinite(length) || length <= 0.f) return false;
	for (float& value : v) value /= length;
	return true;
}

// Two axes at right angles to a third one, for cones. 0x489FB0
inline bool RagdollConeTangents(const RagdollVector& n, RagdollVector& first, RagdollVector& second) {
	if (std::fabs(n[2]) > .5f) first = {n[2]*2.f, n[2], -(2.f*n[0]+n[1])};
	else if (std::fabs(n[1]) > .5f) first = {n[1], -(n[0]+n[2]*2.f), 2.f*n[1]};
	else first = {-(n[2]+n[1]*2.f), 2.f*n[0], n[0]};
	if (!RagdollNormalize(first)) return false;
	second = RagdollCross(n, first);
	return true;
}

enum class RagdollJointKind : uint8_t { Hinge = 1, TwoAxes = 2, Cone = 3, Free = 4 }; // body record +0x40

struct RagdollJoint {
	RagdollJointKind kind = RagdollJointKind::Free;
	uint32_t parent = 0, child = 0;
	RagdollVector parentPivot {}, childPivot {}; // +0, +0x10
	std::array<RagdollVector, 3> parentFrame {}, childFrame {}; // +0x20, +0x50
	float minimum[2] {}, maximum[2] {}; // radians. Cones turn about themselves by the first pair
	float coneAngle = 3.1415927f; // how far the child leans, retail keeps the cosine at +0xD8
	float force = .01f; // what holds it still as long as it is within its limits
	float linearSoftness = 0.f, angularSoftness = 0.f;
	float warmStart = 0.f; // +0x150
	std::array<float, 6> impulses {}; // +0x138
};

// For bodies that are not turned yet: everything is in the space of the model as it was built.
// 0x4FFB30, 0x500890, 0x508BC0, 0x5006F0. `along` is from the start to the end of the child.
inline bool SetupRagdollJoint(RagdollJoint& joint, const RagdollVector& pivot, const RagdollVector& parentCenter,
	const RagdollVector& childCenter, RagdollVector axisA, RagdollVector axisB, RagdollVector along) {
	for (size_t i = 0; i < 3; ++i) {
		joint.parentPivot[i] = pivot[i] - parentCenter[i];
		joint.childPivot[i] = pivot[i] - childCenter[i];
	}
	if (joint.kind == RagdollJointKind::Free) return true;
	if (!RagdollNormalize(axisA)) return false;
	if (joint.kind == RagdollJointKind::Hinge) {
		joint.parentFrame[2] = axisA;
		if (!RagdollContactTangents(axisA, joint.parentFrame[0], joint.parentFrame[1])) return false;
		joint.childFrame = joint.parentFrame;
		return true;
	}
	if (joint.kind == RagdollJointKind::TwoAxes) {
		if (!RagdollNormalize(axisB)) return false;
		joint.parentFrame = {RagdollCross(axisA, axisB), axisA, axisB};
		joint.childFrame = joint.parentFrame;
		return !RagdollTiny(joint.parentFrame[0]);
	}
	if (RagdollTiny(along) || !RagdollNormalize(along)) along = axisA;
	joint.childFrame[2] = along;
	if (!RagdollConeTangents(along, joint.childFrame[0], joint.childFrame[1])) return false;
	joint.parentFrame[2] = axisA;
	joint.parentFrame[0] = RagdollCross(joint.childFrame[1], axisA);
	if (!RagdollTiny(joint.parentFrame[0])) {
		RagdollNormalize(joint.parentFrame[0]);
		joint.parentFrame[1] = RagdollCross(axisA, joint.parentFrame[0]);
		return RagdollNormalize(joint.parentFrame[1]);
	}
	joint.parentFrame[1] = RagdollCross(axisA, joint.childFrame[0]);
	if (!RagdollNormalize(joint.parentFrame[1])) return false;
	joint.parentFrame[0] = RagdollCross(joint.parentFrame[1], axisA);
	return true;
}

using RagdollFrame = std::array<RagdollVector, 3>;
inline RagdollFrame RotateRagdollFrame(const std::array<float, 4>& q, const RagdollFrame& frame) {
	return {RotateRagdollVector(q, frame[0]), RotateRagdollVector(q, frame[1]), RotateRagdollVector(q, frame[2])};
}

// How far the child is turned. All are zero in the model as it was built, and grow when the child turns
// forwards about the axis. For two frames in the world.
inline float RagdollHingeAngle(const RagdollFrame& p, const RagdollFrame& c) { // 0x4FE1F0
	return std::atan2(RagdollDot(p[1], c[0]), RagdollDot(p[0], c[0]));
}
inline float RagdollFirstAngle(const RagdollFrame& p, const RagdollFrame& c) { // 0x4FE660
	return std::atan2(RagdollDot(p[0], c[2]), RagdollDot(p[2], c[2]));
}
inline float RagdollSecondAngle(const RagdollFrame& p, const RagdollFrame& c) { // 0x4FE7A0
	return std::atan2(RagdollDot(p[1], c[0]), RagdollDot(p[1], c[1]));
}
inline float RagdollTwistAngle(const RagdollFrame& p, const RagdollFrame& c) { // 0x5076F0
	return std::atan2(-RagdollDot(p[0], c[1]), RagdollDot(p[0], c[0]));
}

struct RagdollJointRow {
	RagdollImpulseRow row;
	float error = 0.f; // what the step has to undo
};

// Six rows for every kind: 0x502910, 0x504BF0, 0x507180, 0x509050. `open` widens all limits, in radians
inline std::array<RagdollJointRow, 6> BuildRagdollJointRows(const RagdollJoint& joint,
	const RagdollImpulseBody& parent, const RagdollImpulseBody& child, float open = 0.f) {
	constexpr float unbounded = 3.402823466e38f;
	std::array<RagdollJointRow, 6> rows {};
	const int32_t first = int32_t(joint.parent);
	const auto parentArm = RotateRagdollVector(parent.orientation, joint.parentPivot);
	const auto childArm = RotateRagdollVector(child.orientation, joint.childPivot);
	std::array<RagdollImpulseRow, 3> anchors;
	BuildRagdollAnchorRows(anchors, first, joint.child, parentArm, childArm);
	for (size_t i = 0; i < 3; ++i) {
		rows[i].row = anchors[i];
		rows[i].error = (child.position[i] + childArm[i]) - (parent.position[i] + parentArm[i]);
		rows[i].row.lower = -unbounded;
		rows[i].row.upper = unbounded;
	}
	const RagdollFrame p = RotateRagdollFrame(parent.orientation, joint.parentFrame);
	const RagdollFrame c = RotateRagdollFrame(child.orientation, joint.childFrame);
	// Holds on with the force of the joint
	auto turn = [&](size_t i, const RagdollVector& axis) {
		BuildRagdollAngularRow(rows[i].row, first, joint.child, axis);
		rows[i].row.lower = -joint.force;
		rows[i].row.upper = joint.force;
	};
	// Keeps an axis of the child at right angles to one of the parent
	auto square = [&](size_t i, const RagdollVector& ofParent, const RagdollVector& ofChild, float error) {
		BuildRagdollAngularRow(rows[i].row, first, joint.child, RagdollCross(ofChild, ofParent));
		rows[i].error = error;
		rows[i].row.lower = -unbounded;
		rows[i].row.upper = unbounded;
	};
	auto limit = [&](size_t i, const RagdollVector& axis, float angle, size_t pair) {
		RagdollAxisSettings settings;
		settings.limited = settings.motor = true;
		settings.position = angle;
		settings.minimum = joint.minimum[pair] - open;
		settings.maximum = joint.maximum[pair] + open;
		settings.maximumForce = joint.force;
		settings.tolerance = .035f;
		RagdollAxisTerms terms;
		RagdollAngularTerms(settings, terms);
		BuildRagdollAngularRow(rows[i].row, first, joint.child, axis);
		rows[i].error = terms.error;
		rows[i].row.lower = terms.lower;
		rows[i].row.upper = terms.upper;
	};
	switch (joint.kind) {
	case RagdollJointKind::Hinge: {
		float errors[2] {RagdollDot(p[0], c[2]), RagdollDot(p[1], c[2])};
		if (RagdollDot(p[2], c[2]) < 0.f) // more than a quarter turn off: all the way back
			for (float& error : errors) error = error >= 0.f ? -1.f : 1.f;
		square(3, p[0], c[2], errors[0]);
		square(4, p[1], c[2], errors[1]);
		limit(5, c[2], RagdollHingeAngle(p, c), 0);
		break;
	}
	case RagdollJointKind::TwoAxes:
		square(3, p[1], c[2], RagdollDot(p[1], c[2]));
		limit(4, p[1], RagdollFirstAngle(p, c), 0);
		limit(5, c[2], RagdollSecondAngle(p, c), 1);
		break;
	case RagdollJointKind::Cone: {
		const float cosine = RagdollDot(p[2], c[2]);
		RagdollVector swing = RagdollCross(c[2], p[2]), third;
		if (RagdollTiny(swing)) RagdollConeTangents(c[2], swing, third);
		else {
			RagdollNormalize(swing);
			third = RagdollCross(c[2], swing);
		}
		turn(3, swing);
		const float limited = std::cos(std::min(joint.coneAngle + open, 3.1415927f));
		if (std::fabs(cosine) < .9900000095367432f && cosine <= limited) { // 0x5076F0
			rows[3].error = (cosine - limited) + .009999999776482582f;
			rows[3].row.lower = 0.f;
			rows[3].row.upper = unbounded;
		}
		turn(4, c[2]);
		const float twist = RagdollTwistAngle(p, c);
		if (const float low = joint.minimum[0] - open, high = joint.maximum[0] + open; twist <= low) {
			rows[4].error = (twist - low) + .035f;
			rows[4].row.lower = 0.f;
			rows[4].row.upper = unbounded;
		} else if (twist >= high) {
			rows[4].error = (twist - high) - .035f;
			rows[4].row.lower = -unbounded;
			rows[4].row.upper = 0.f;
		}
		turn(5, third);
		break;
	}
	case RagdollJointKind::Free: {
		const RagdollFrame axes = RotateRagdollFrame(parent.orientation, {{{1,0,0},{0,1,0},{0,0,1}}});
		for (size_t i = 0; i < 3; ++i) turn(3 + i, axes[i]);
		break;
	}
	}
	for (size_t i = 0; i < 6; ++i) rows[i].row.softness = i < 3 ? joint.linearSoftness : joint.angularSoftness;
	return rows;
}

}
