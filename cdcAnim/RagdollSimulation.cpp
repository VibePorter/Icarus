#include "RagdollSimulation.h"
#include <algorithm>
#include <cmath>
#include "RagdollContacts.h"
#include "RagdollInitialize.h"

namespace cdc {
namespace {

constexpr float errorReduction = .1f, contactAllowance = 1.f, restitutionThreshold = 5.f; // 0x4C7E00
constexpr float maxSpeed = 600.f, maxTurn = 1.5f; // 0x513480
constexpr float slideSpeed = 100.f; // 0x4FABD0
constexpr float quietTime = 30.f;
constexpr uint32_t maxPasses = 10; // "Physics/Max TSI iterations"
constexpr uint32_t maxContacts = 32;
constexpr float sameContact = 10.f;
constexpr float degree = 0.017453292519943295f;
// 0x4736E0 opens the limits by 85 degrees and closes them in a time that the graph has, which is a guess here
constexpr float opened = 1.4835298641951802f, closing = 15.f;

Vector vector(const RagdollVector& v) { return {v[0], v[1], v[2], 0.f}; }
RagdollVector plus(const RagdollVector& a, const RagdollVector& b, float scale = 1.f) {
	return {a[0] + b[0] * scale, a[1] + b[1] * scale, a[2] + b[2] * scale};
}
bool finite(const RagdollVector& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

// Retail divides by the largest part of the speed and not by its length
void cap(float *speed, float limit) {
	if (speed[0] * speed[0] + speed[1] * speed[1] + speed[2] * speed[2] <= limit * limit)
		return;
	const float largest = std::max({std::fabs(speed[0]), std::fabs(speed[1]), std::fabs(speed[2])});
	for (uint32_t i = 0; i < 3; i++)
		speed[i] *= limit / largest;
}

// Where two capsules touch, for the second one. Not from retail.
bool capsuleContact(const RagdollVector& a, const RagdollVector& b, float radius, const CollideShape& other, CollideContactPoint& out) {
	const RagdollVector center {other.center.x, other.center.y, other.center.z}, axis {other.axes[2].x, other.axes[2].y, other.axes[2].z};
	const RagdollVector way = plus(b, a, -1.f), from = plus(a, center, -1.f);
	const float half = other.half[2], length = RagdollDot(way, way), along = RagdollDot(way, axis);
	const float divisor = length - along * along;
	float s = divisor > 1e-4f ? std::clamp((along * RagdollDot(from, axis) - RagdollDot(way, from)) / divisor, 0.f, 1.f) : .5f;
	const float t = std::clamp(RagdollDot(plus(from, way, s), axis), -half, half);
	const RagdollVector there = plus(center, axis, t);
	if (length > 1e-4f)
		s = std::clamp(RagdollDot(plus(there, a, -1.f), way) / length, 0.f, 1.f);
	RagdollVector normal = plus(plus(a, way, s), there, -1.f);
	const float distance = std::sqrt(RagdollDot(normal, normal));
	if (distance >= radius + other.radius)
		return false;
	if (distance < 1e-3f || !RagdollNormalize(normal))
		normal = {0.f, 0.f, 1.f};
	out.position = vector(plus(there, normal, other.radius));
	out.normal = vector(normal);
	out.separation = distance - radius - other.radius;
	return true;
}

}

std::unique_ptr<RagdollSimulation> RagdollSimulation::Make(const RagdollVariant& rig, std::span<const RagdollVector> built,
	std::span<const Pose> now, std::span<const Pose> before, float seconds, SelfContacts contacts) {
	if (rig.bodies.empty() || rig.bodies.size() > maxBodies || built.size() != now.size())
		return nullptr;
	const bool moved = before.size() == now.size() && seconds > 0.f;
	auto made = std::unique_ptr<RagdollSimulation>(new RagdollSimulation);
	made->selfContacts = contacts;
	made->linearDamping = rig.linearDamping;
	made->angularDamping = rig.angularDamping;
	made->sleeps = rig.sleeps;
	made->sleepLinear = rig.sleepLinearSpeed;
	made->sleepAngular = rig.sleepAngularSpeed;
	made->passes = std::min(std::max<uint32_t>(5, rig.passes), maxPasses); // 0x5121B0, 0x512D00
	made->placesBones = rig.bodiesPlaceBones;
	std::vector<RagdollVector> centers;
	for (uint32_t i = 0; i < rig.bodies.size(); i++) { // 0x5112A0, 0x5107B0
		const RagdollBody& body = rig.bodies[i];
		if (body.bone >= built.size() || body.startBone >= built.size() || body.endBone >= built.size() || body.parent >= int32_t(i) || (i && body.parent < 0))
			return nullptr;
		const RagdollVector startOffset {body.startOffset.x, body.startOffset.y, body.startOffset.z};
		const RagdollVector start = plus(built[body.startBone], startOffset);
		const RagdollVector end = plus(built[body.endBone], {body.endOffset.x, body.endOffset.y, body.endOffset.z});
		const RagdollVector along = plus(end, start, -1.f);
		const float length = std::sqrt(RagdollDot(along, along));
		const float radius = body.radius * rig.radiusScale, second = body.secondRadius * rig.radiusScale;

		Part part;
		part.bone = body.bone;

		part.mass = body.mass * rig.massScale * .01f;
		part.friction = std::max(body.bodyParameter3C * (rig.frictionScale > 0.f ? rig.frictionScale : 1.f), 0.f);
		std::array<float, 9> inertia;
		std::array<float, 4> turned;
		if (!std::isfinite(length) || !(part.mass > 0.f) || !RagdollShapeOrientation(body.box, along, turned) ||
			!RagdollShapeInertia(body.box, part.mass * rig.inertiaScale, length, radius, second, inertia) ||
			!InvertRagdollInertia(RotateRagdollInertia(inertia, turned), part.inverseInertia))
			return nullptr;
		if (body.box) {
			const float half[] {length * .5f, radius, second};
			const float round = std::min({half[0], half[1], half[2]});
			for (float y : {-1.f, 1.f})
				for (float z : {-1.f, 1.f}) {
					const float a = half[0] - round, b = y * (half[1] - round), c = z * (half[2] - round);
					if ((y > 0.f && half[1] == round) || (z > 0.f && half[2] == round))
						continue; // the same one again
					part.capsules.push_back({RotateRagdollVector(turned, {-a, b, c}), RotateRagdollVector(turned, {a, b, c}), round});
				}
			part.thinnest = round;
			part.reach = std::sqrt(half[0] * half[0] + half[1] * half[1] + half[2] * half[2]);
		} else {
			const RagdollVector half = plus({}, along, .5f);
			part.capsules.push_back({plus({}, half, -1.f), half, radius});
			part.thinnest = radius;
			part.reach = length * .5f + radius;
		}
		if (!(part.thinnest > 0.f))
			return nullptr;

		RagdollBodyPlacement placed;
		// The offset is from the start, which is the same bone in all data that was looked at
		const Pose& bone = now[body.startBone];
		if (!PlaceRagdollBody(start, end, startOffset, bone.position, bone.rotation, placed))
			return nullptr;
		part.centerOffset = placed.centerOffset;
		if (moved) {
			const Pose &a = now[body.startBone], &b = now[body.endBone], &c = before[body.startBone], &d = before[body.endBone];
			const auto linear = RagdollInitialLinearVelocity(a.position, b.position, c.position, d.position, seconds);
			const auto angular = body.startBone == body.endBone ? RagdollInitialBoneAngularVelocity(a.rotation, c.rotation) :
				RagdollInitialEndpointAngularVelocity(a.position, b.position, c.position, d.position, seconds);
			for (uint32_t k = 0; k < 3; k++)
				placed.body.motion[k] = linear[k], placed.body.motion[4 + k] = angular[k];
		}
		const RagdollVector center = plus(start, along, .5f);
		if (i && body.joint) {
			RagdollJoint joint;
			joint.kind = RagdollJointKind(std::min(body.joint, 4u));
			joint.parent = uint32_t(body.parent);
			joint.child = i;
			joint.minimum[0] = body.angles[0] * degree, joint.maximum[0] = body.angles[1] * degree;
			joint.minimum[1] = body.angles[2] * degree, joint.maximum[1] = body.angles[3] * degree;
			joint.coneAngle = body.angles[4] * degree;
			joint.force = std::max(body.jointAxisParameter * (rig.jointForceScale > 0.f ? rig.jointForceScale : 1.f), .01f);
			joint.linearSoftness = std::max(rig.linearSoftness, 0.f);
			joint.angularSoftness = std::max(rig.angularSoftness, 0.f);
			joint.warmStart = std::clamp(rig.warmStart, 0.f, 1.f);
			if (!SetupRagdollJoint(joint, plus(start, {body.jointOffset.x, body.jointOffset.y, body.jointOffset.z}), centers[joint.parent], center,
				{body.jointAxisA.x, body.jointAxisA.y, body.jointAxisA.z}, {body.jointAxisB.x, body.jointAxisB.y, body.jointAxisB.z}, along))
				return nullptr;
			made->joints.push_back(joint);
		}
		if (contacts != SelfContacts::Disabled) {
			const RagdollImpulseBody rest {center};
			for (uint32_t first = 0; first < i; ++first) {
				const RagdollImpulseBody otherRest {centers[first]};
				// The rounded proxies may overlap in the authored bind pose.
				// Fighting those built-in intersections would load the joints at rest.
				if (int32_t(first) == body.parent ||
				    FindPairContact(made->parts[first], otherRest, part, rest).separation < -contactAllowance)
					part.excludedPairs |= uint32_t(1) << first;
			}
		}
		centers.push_back(center);
		made->parts.push_back(std::move(part));
		made->bodies.push_back(placed.body);
	}
	return made;
}

RagdollVector RagdollSimulation::GetBonePosition(uint32_t body) const {
	return plus(bodies[body].position, RotateRagdollVector(bodies[body].orientation, parts[body].centerOffset), -1.f);
}

void RagdollSimulation::Push(uint32_t body, const RagdollVector& speed) {
	if (body >= bodies.size() || !finite(speed))
		return;
	for (uint32_t i = 0; i < 3; i++)
		bodies[body].motion[i] += speed[i];
	Wake();
}

void RagdollSimulation::Step(float seconds, const RagdollGround& ground) {
	const StepEntry entry {this, &ground};
	StepTogether(seconds, stepping, {&entry, 1});
}

void RagdollSimulation::StepTogether(float seconds, RagdollStepState& clock, std::span<const StepEntry> entries) {
	struct Bounds { RagdollVector min, max; };
	std::vector<Bounds> bounds;
	if (entries.size() > 1)
		bounds.resize(entries.size());
	const auto steps = PrepareRagdollStepsFromSeconds(clock, seconds);
	for (uint32_t step = 0; step < steps.count; ++step) {
		const float time = steps.duration[step];
		if (time <= 0.f)
			continue;
		for (const auto& entry : entries)
			if (!entry.simulation->asleep)
				entry.simulation->Advance(time, *entry.ground);
		for (size_t rig = 0; rig < bounds.size(); ++rig) {
			auto& range = bounds[rig];
			range = {{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
			const auto& sim = *entries[rig].simulation;
			for (uint32_t body = 0; body < sim.NumBodies(); ++body) {
				const auto& center = sim.bodies[body].position;
				const float reach = sim.parts[body].reach;
				for (size_t axis = 0; axis < 3; ++axis) {
					range.min[axis] = std::min(range.min[axis], center[axis] - reach);
					range.max[axis] = std::max(range.max[axis], center[axis] + reach);
				}
			}
		}
		for (size_t second = 1; second < bounds.size(); ++second) {
			for (size_t first = 0; first < second; ++first) {
				const auto& a = bounds[first];
				const auto& b = bounds[second];
				bool overlap = true;
				for (size_t axis = 0; axis < 3; ++axis)
					overlap &= a.min[axis] <= b.max[axis] && b.min[axis] <= a.max[axis];
				if (overlap)
					entries[first].simulation->ResolveContacts(*entries[second].simulation, time);
			}
		}
		for (const auto& entry : entries)
			if (!entry.simulation->asleep)
				entry.simulation->FinishStep(time);
	}
}

CollideContactPoint RagdollSimulation::FindPairContact(const Part& first, const RagdollImpulseBody& a,
	const Part& second, const RagdollImpulseBody& b) {
	CollideContactPoint deepest {};
	const auto delta = plus(b.position, a.position, -1.f);
	const float reach = first.reach + second.reach;
	if (RagdollDot(delta, delta) >= reach * reach)
		return deepest;
	for (const Capsule& left : first.capsules) {
		const auto start = plus(a.position, RotateRagdollVector(a.orientation, left.start));
		const auto end = plus(a.position, RotateRagdollVector(a.orientation, left.end));
		auto axis = plus(end, start, -1.f);
		const float length = std::sqrt(RagdollDot(axis, axis));
		if (!RagdollNormalize(axis))
			axis = {0.f, 0.f, 1.f};
		CollideShape shape {};
		shape.center = vector(plus(start, plus(end, start, -1.f), .5f));
		shape.axes[2] = vector(axis);
		shape.half[2] = length * .5f;
		shape.radius = left.radius;
		for (const Capsule& right : second.capsules) {
			const auto p = plus(b.position, RotateRagdollVector(b.orientation, right.start));
			const auto q = plus(b.position, RotateRagdollVector(b.orientation, right.end));
			CollideContactPoint candidate {};
			if (capsuleContact(p, q, right.radius, shape, candidate) && candidate.separation < deepest.separation)
				deepest = candidate;
		}
	}
	return deepest;
}

void RagdollSimulation::ResolveContacts(RagdollSimulation& other, float time) {
	if (asleep && other.asleep)
		return;

	for (uint32_t first = 0; first < NumBodies(); ++first) {
		auto& a = bodies[first];
		const auto& left = parts[first];
		for (uint32_t second = 0; second < other.NumBodies(); ++second) {
			auto& b = other.bodies[second];
			const auto& right = other.parts[second];
			const auto contact = FindPairContact(left, a, right, b);
			if (contact.separation >= 0.f)
				continue;
			const RagdollVector normal {contact.normal.x, contact.normal.y, contact.normal.z};
			const RagdollVector point = plus({contact.position.x, contact.position.y, contact.position.z},
				normal, contact.separation * .5f);
			RagdollImpulseRow row;
			BuildRagdollPairContactRow(row, 0, 1, plus(point, a.position, -1.f), plus(point, b.position, -1.f), normal);

			float normalSpeed = 0.f;
			for (size_t lane = 0; lane < 8; ++lane)
				normalSpeed += row.jacobianFirst[lane] * a.motion[lane] + row.jacobianSecond[lane] * b.motion[lane];
			// Resting loads are supported without waking the lower rig every
			// frame. A closing impact above one step of gravity wakes it.
			const float wakeSpeed = gravity * time + 1.f;
			if (normalSpeed < -wakeSpeed) {
				if (asleep)
					Wake();
				if (other.asleep)
					other.Wake();
			}

			const RagdollImpulseMass masses[] {
				asleep ? RagdollImpulseMass{} : RagdollImpulseMass{1.f / left.mass,
					RotateRagdollInertia(left.inverseInertia, a.orientation)},
				other.asleep ? RagdollImpulseMass{} : RagdollImpulseMass{1.f / right.mass,
					RotateRagdollInertia(right.inverseInertia, b.orientation)}
			};
			PrepareRagdollImpulseRow(row, masses, 1.f, 0.f);
			// The terrain phase already supports these bodies. Keep the pair
			// phase from driving them back into the supporting surface.
			const auto alongSupport = [](const RagdollVector& delta, const RagdollVector& support) {
				return plus(delta, support, -std::min(RagdollDot(delta, support), 0.f));
			};
			const auto stripInward = [&](auto& response, const RagdollVector& support) {
				const auto allowed = alongSupport({response[0], response[1], response[2]}, support);
				std::copy(allowed.begin(), allowed.end(), response.begin());
			};
			stripInward(row.responseFirst, supportNormals[first]);
			stripInward(row.responseSecond, other.supportNormals[second]);
			float diagonal = 0.f;
			for (size_t lane = 0; lane < 8; ++lane)
				diagonal += row.jacobianFirst[lane] * row.responseFirst[lane] +
				            row.jacobianSecond[lane] * row.responseSecond[lane];
			// Nearly blocked directions must not amplify a glancing blow.
			const float minimum = row.inverseEffectiveMass > 0.f ? .05f / row.inverseEffectiveMass : 0.f;
			const float impulse = diagonal > 0.f ? std::max(-normalSpeed / std::max(diagonal, minimum), 0.f) : 0.f;
			for (size_t lane = 0; lane < 8; ++lane) {
				a.motion[lane] += row.responseFirst[lane] * impulse;
				b.motion[lane] += row.responseSecond[lane] * impulse;
			}
			const auto moveFirst = alongSupport(plus({}, normal, -masses[0].inverseMass), supportNormals[first]);
			const auto moveSecond = alongSupport(plus({}, normal, masses[1].inverseMass), other.supportNormals[second]);
			const float total = RagdollDot(plus(moveSecond, moveFirst, -1.f), normal);
			if (total > 0.f) {
				const float inverseMass = masses[0].inverseMass + masses[1].inverseMass;
				const float error = std::max(-contact.separation - contactAllowance, 0.f) * .5f /
					std::max(total, inverseMass * .25f);
				a.position = plus(a.position, moveFirst, error);
				b.position = plus(b.position, moveSecond, error);
			}
		}
	}
}

void RagdollSimulation::Advance(float time, const RagdollGround& ground) { // 0x511BE0
	const uint32_t count = NumBodies();
	const auto previous = bodies; // for when something goes wrong
	RagdollVector min {INFINITY, INFINITY, INFINITY}, max {-INFINITY, -INFINITY, -INFINITY};
	for (uint32_t i = 0; i < count; i++)
		for (uint32_t k = 0; k < 3; k++) {
			const float margin = parts[i].reach + (std::fabs(bodies[i].motion[k]) + gravity * time) * time + 30.f;
			min[k] = std::min(min[k], bodies[i].position[k] - margin);
			max[k] = std::max(max[k], bodies[i].position[k] + margin);
		}
	around.triangles.clear();
	around.shapes.clear();
	if (ground)
		ground(vector(min), vector(max), around);

	std::array<RagdollImpulseMass, maxBodies> masses;
	std::array<std::array<float, 8>, maxBodies> external {};
	std::array<std::array<float, 9>, maxBodies> inverse;
	for (uint32_t i = 0; i < count; i++) { // 0x512AF0
		inverse[i] = RotateRagdollInertia(parts[i].inverseInertia, bodies[i].orientation);
		masses[i] = {1.f / parts[i].mass, inverse[i]};
		external[i][2] = -gravity;
		DampRagdollBody(bodies[i], time, linearDamping, angularDamping);
	}

	std::vector<RagdollImpulseRow> rows;
	rows.reserve(joints.size() * 6 + count * 8);
	struct Goal { float error, speed; };
	std::vector<Goal> goals;
	const float open = opened * std::max(1.f - age / closing, 0.f);
	for (const RagdollJoint& joint : joints) {
		auto built = BuildRagdollJointRows(joint, bodies[joint.parent], bodies[joint.child], open);
		for (uint32_t i = 0; i < 6; i++) {
			RagdollImpulseRow& row = built[i].row;
			row.impulse = std::clamp(joint.impulses[i] * joint.warmStart, row.lower, row.upper);
			row.softness /= time;
			rows.push_back(row);
			goals.push_back({built[i].error, 0.f});
		}
	}
	const size_t numJointRows = rows.size();
	struct Contact { uint32_t body, firstRow, numPoints; bool holds; RagdollVector normal; std::array<RagdollVector, 5> points; };
	std::vector<Contact> made;
	touches.resize(count);
	supportNormals.fill({});

	std::vector<CollideContactPoint> contacts;
	std::array<RagdollTerrainManifold, maxContacts> manifolds;
	for (uint32_t i = 0; i < count; i++) {
		const RagdollImpulseBody& body = bodies[i];
		const Part& part = parts[i];
		contacts.clear();
		for (const Capsule& capsule : part.capsules) {
			const RagdollVector a = plus(body.position, RotateRagdollVector(body.orientation, capsule.start));
			const RagdollVector b = plus(body.position, RotateRagdollVector(body.orientation, capsule.end));
			CollideContactPoint found[2];
			for (const auto& triangle : around.triangles) {
				bool apart = false;
				for (uint32_t k = 0; k < 3 && !apart; k++) {
					const float u = triangle.face.vertices[0].vec128[k], v = triangle.face.vertices[1].vec128[k], w = triangle.face.vertices[2].vec128[k];
					apart = std::min({u, v, w}) > std::max(a[k], b[k]) + capsule.radius || std::max({u, v, w}) < std::min(a[k], b[k]) - capsule.radius;
				}
				if (!apart)
					contacts.insert(contacts.end(), found, found + CollideCapsuleSegmentContacts(vector(a), vector(b), capsule.radius, triangle.face, true, found, 2));
			}
			for (const auto& shape : around.shapes)
				if (capsuleContact(a, b, capsule.radius, shape.shape, found[0]))
					contacts.push_back(found[0]);
		}
		if (contacts.size() > maxContacts) {
			std::nth_element(contacts.begin(), contacts.begin() + maxContacts, contacts.end(), [](const auto& a, const auto& b) { return a.separation < b.separation; });
			contacts.resize(maxContacts);
		}
		const uint32_t groups = ReduceRagdollTerrainContacts(contacts, manifolds);
		for (uint32_t g = 0; g < groups; g++) { // 0x498740, 0x4FABD0
			const RagdollTerrainManifold& manifold = manifolds[g];
			RagdollTerrainPoint points[5];
			RagdollVector middle {};
			for (uint32_t p = 0; p < manifold.count; p++) {
				const auto& point = manifold.points[p];
				points[p].position = {point.position.x, point.position.y, point.position.z};
				points[p].separation = point.separation;
				if (point.separation <= 0.f && manifold.normal[2] > supportNormals[i][2])
					supportNormals[i] = manifold.normal;
				middle = plus(middle, points[p].position, manifold.pointWeight);
			}
			const RagdollVector arm = plus(middle, body.position, -1.f);
			const auto slideAt = [&](const RagdollVector& from) {
				const RagdollVector turn = RagdollCross({body.motion[4], body.motion[5], body.motion[6]}, from);
				const RagdollVector moves = plus({body.motion[0], body.motion[1], body.motion[2]}, turn);
				return plus(moves, manifold.normal, -RagdollDot(moves, manifold.normal));
			};
			const RagdollVector slide = slideAt(arm);
			const float speed = std::sqrt(RagdollDot(slide, slide));
			float fastest = 0.f;
			for (uint32_t p = 0; p < manifold.count; p++) {
				const RagdollVector moves = slideAt(plus(points[p].position, body.position, -1.f));
				fastest = std::max(fastest, RagdollDot(moves, moves));
			}
			RagdollTerrainMaterial material;
			material.restitutionThreshold = restitutionThreshold;
			material.contactAllowance = contactAllowance;
			// Each point takes over the force of the nearest one before. 0x4FA330
			std::array<float, 5> pressed {};
			RagdollVector firstForce {};
			float pressure = 0.f;
			for (uint32_t p = 0; p < manifold.count; p++) {
				Touch *nearest = nullptr;
				float best = sameContact * sameContact;
				for (Touch& touch : touches[i]) {
					const RagdollVector off = plus(touch.position, points[p].position, -1.f);
					if (const float square = RagdollDot(off, off); !touch.used && square < best)
						nearest = &touch, best = square;
				}
				if (!nearest)
					continue;
				nearest->used = true;
				pressed[p] = std::max(RagdollDot(nearest->force, manifold.normal), 0.f);
				pressure += pressed[p];
				if (!p)
					firstForce = nearest->force;
			}
			float budget = part.mass * part.friction * gravity;
			if (pressure > 0.f)
				budget = std::min(budget * 4.f, part.friction * pressure);
			// No more than what stops it now. That leaves out gravity, so that people creep down steep slopes
			material.tangentialForceBudget = std::min(budget, std::sqrt(fastest) * part.mass / time);
			if (speed > slideSpeed) {
				material.disableTangents = true;
				const RagdollVector force = plus({}, slide, -material.tangentialForceBudget / speed), torque = RagdollCross(arm, force);
				for (uint32_t k = 0; k < 3; k++) {
					external[i][k] += force[k] / part.mass;
					external[i][4 + k] += inverse[i][k * 3] * torque[0] + inverse[i][k * 3 + 1] * torque[1] + inverse[i][k * 3 + 2] * torque[2];
				}
			}
			RagdollPreparedTerrainRow prepared[8];
			const size_t written = BuildRagdollTerrainRows(i, body.position, manifold.normal, {points, manifold.count}, material, prepared);
			if (!written)
				continue;
			const bool holds = material.tangentialForceBudget > 0.f && !material.disableTangents;
			for (uint32_t p = 0; p < manifold.count; p++)
				prepared[p].row.impulse = pressed[p];
			RagdollVector tangents[2];
			if (holds && RagdollContactTangents(manifold.normal, tangents[0], tangents[1]))
				for (uint32_t t = 0; t < 2; t++)
					prepared[manifold.count + t].row.impulse = std::clamp(RagdollDot(firstForce, tangents[t]), -material.tangentialForceBudget, material.tangentialForceBudget);
			Contact& contact = made.emplace_back(Contact {i, uint32_t(rows.size()), manifold.count, holds, manifold.normal, {}});
			for (uint32_t p = 0; p < manifold.count; p++)
				contact.points[p] = points[p].position;
			for (size_t r = 0; r < written; r++) {
				rows.push_back(prepared[r].row);
				goals.push_back({prepared[r].error, prepared[r].targetSpeed});
			}
		}
	}

	nextPairTouches.clear();
	auto previousTouch = pairTouches.begin();
	if (selfContacts != SelfContacts::Disabled) {
		for (uint32_t second = 1; second < count; ++second) {
			const auto& b = bodies[second];
			for (uint32_t first = 0; first < second; ++first) {
				if (parts[second].excludedPairs & (uint32_t(1) << first))
					continue;
				const auto& a = bodies[first];
				const auto contact = FindPairContact(parts[first], a, parts[second], b);
				if (contact.separation >= 0.f)
					continue;
				const RagdollVector normal {contact.normal.x, contact.normal.y, contact.normal.z};
				const RagdollVector position = plus({contact.position.x, contact.position.y, contact.position.z},
					normal, contact.separation * .5f);
				const auto firstArm = plus(position, a.position, -1.f);
				const auto secondArm = plus(position, b.position, -1.f);
				const uint32_t key = second * maxBodies + first;
				const uint32_t normalRow = uint32_t(rows.size());
				RagdollVector force {};
				// Retail 0x4FA330 matches nearby contacts. The local pair key
				// and normal check keep separate contacts from sharing a force.
				while (previousTouch != pairTouches.end() && previousTouch->key < key)
					++previousTouch;
				if (selfContacts == SelfContacts::Friction && previousTouch != pairTouches.end() && previousTouch->key == key) {
					const auto offset = plus(position, previousTouch->position, -1.f);
					if (RagdollDot(offset, offset) < sameContact * sameContact &&
					    RagdollDot(normal, previousTouch->normal) > .95f)
						force = previousTouch->force;
				}

				RagdollImpulseRow row;
				BuildRagdollPairContactRow(row, first, second, firstArm, secondArm, normal);
				row.impulse = std::max(RagdollDot(force, normal), 0.f);
				rows.push_back(row);
				goals.push_back({std::min(contact.separation + contactAllowance, 0.f), 0.f});
				PairTouch touch {key, normalRow, position, normal, {}, {}};
				const float friction = selfContacts == SelfContacts::Friction
					? std::min(parts[first].friction, parts[second].friction) : 0.f;
				if (friction > 0.f && RagdollContactTangents(normal, touch.tangents[0], touch.tangents[1])) {
					// Retail prepares a friction limit from the available load
					// and cached normal forces before solving (0x4FABD0).
					const float initial = friction * std::min(parts[first].mass, parts[second].mass) * gravity;
					const float budget = row.impulse > 0.f
						? std::min(initial * 4.f, friction * row.impulse) : initial;
					for (const auto& tangent : touch.tangents) {
						RagdollImpulseRow slide;
						BuildRagdollPairContactRow(slide, first, second, firstArm, secondArm, tangent);
						slide.lower = -budget;
						slide.upper = budget;
						slide.impulse = std::clamp(RagdollDot(force, tangent), -budget, budget);
						rows.push_back(slide);
						goals.push_back({});
					}
				}
				if (selfContacts == SelfContacts::Friction)
					nextPairTouches.push_back(touch);
			}
		}
	}

	std::array<RagdollImpulseBody, maxBodies> solved {}; // accelerations
	for (size_t i = 0; i < rows.size(); i++) { // 0x5121B0, 0x512650, 0x512530
		RagdollImpulseRow& row = rows[i];
		PrepareRagdollImpulseRow(row, {masses.data(), count}, 1.f, row.softness);
		if (!PrepareRagdollRowBias(row, {bodies.data(), count}, {external.data(), count}, time, goals[i].error, goals[i].speed, errorReduction))
			row.inverseEffectiveMass = row.impulse = 0.f;
		for (uint32_t lane = 0; lane < 8 && row.impulse != 0.f; lane++) {
			if (row.first >= 0)
				solved[row.first].motion[lane] += row.responseFirst[lane] * row.impulse;
			solved[row.second].motion[lane] += row.responseSecond[lane] * row.impulse;
		}
	}
	SolveRagdollImpulseRows({solved.data(), count}, rows, passes);
	for (auto& touch : nextPairTouches) {
		touch.force = plus({}, touch.normal, rows[touch.firstRow].impulse);
		if (RagdollDot(touch.tangents[0], touch.tangents[0]) > 0.f)
			for (size_t t = 0; t < touch.tangents.size(); ++t)
				touch.force = plus(touch.force, touch.tangents[t], rows[touch.firstRow + 1 + t].impulse);
	}
	pairTouches.swap(nextPairTouches);
	for (size_t i = 0; i < numJointRows; i++)
		joints[i / 6].impulses[i % 6] = rows[i].impulse;
	for (auto& list : touches)
		list.clear();
	for (const Contact& contact : made) {
		RagdollVector sideways {}, tangents[2];
		if (contact.holds && RagdollContactTangents(contact.normal, tangents[0], tangents[1]))
			for (uint32_t t = 0; t < 2; t++)
				sideways = plus(sideways, tangents[t], rows[contact.firstRow + contact.numPoints + t].impulse);
		for (uint32_t p = 0; p < contact.numPoints; p++)
			touches[contact.body].push_back({contact.points[p], plus(sideways, contact.normal, rows[contact.firstRow + p].impulse), false});
	}

	bool sane = true;
	for (uint32_t i = 0; i < count; i++) { // 0x513480
		RagdollImpulseBody& body = bodies[i];
		ApplyRagdollSolvedAcceleration(body, external[i], solved[i], time);
		cap(&body.motion[0], maxSpeed);
		cap(&body.motion[4], maxTurn);
		Integrate(i, time);
		for (float value : body.motion)
			sane = sane && std::isfinite(value);
		sane = sane && finite(body.position);
	}
	age += time;
	if (!sane) {
		bodies = previous;
		asleep = true;
		for (auto& body : bodies)
			body.motion = {};
	}
}

void RagdollSimulation::FinishStep(float time) {
	const bool still = std::all_of(bodies.begin(), bodies.end(), [&](const auto& body) {
		const auto& m = body.motion;
		return m[0] * m[0] + m[1] * m[1] + m[2] * m[2] < sleepLinear * sleepLinear &&
			m[4] * m[4] + m[5] * m[5] + m[6] * m[6] < sleepAngular * sleepAngular;
	});
	quiet = still ? quiet + time : 0.f;
	if (sleeps && quiet >= quietTime) {
		asleep = true;
		for (auto& body : bodies)
			body.motion = {};
	}
}

void RagdollSimulation::Integrate(uint32_t index, float time) { // 0x4F92F0, 0x513AA0
	RagdollImpulseBody& body = bodies[index];
	const RagdollImpulseBody old = body;
	IntegrateRagdollBody(body, time);
	const float size = parts[index].thinnest;
	const RagdollVector moved = plus(body.position, old.position, -1.f);
	if (RagdollDot(moved, moved) * 2.25f <= size * size)
		return;
	// Fast enough to get through something: its center has to stay in front
	const float distance = size * .5f;
	for (uint32_t i = 0; i < 4; i++) {
		RagdollVector way = plus(body.position, old.position, -1.f);
		const RagdollVector full = way;
		if (!RagdollNormalize(way))
			return;
		const Vector from = vector(old.position), to = vector(plus(body.position, way, distance));
		CollideHit hit;
		bool found = false;
		for (const auto& triangle : around.triangles)
			found |= CollideLine(triangle.face, from, to, hit);
		for (const auto& shape : around.shapes)
			found |= CollideLine(shape.shape, from, to, hit);
		if (!found)
			return;
		const RagdollVector normal {hit.normal.x, hit.normal.y, hit.normal.z};
		const float length = std::sqrt(RagdollDot(full, full)) + distance;
		const RagdollVector at = plus(old.position, way, length * hit.fraction);
		const float ahead = RagdollDot(plus(body.position, at, -1.f), normal);
		if (ahead >= distance)
			return;
		body.position = plus(body.position, normal, distance - ahead + .01f);
	}
	body = old;
	body.motion = {};
}

}
