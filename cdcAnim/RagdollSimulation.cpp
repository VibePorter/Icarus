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
constexpr float restDistance = 2.f; // not from retail: who moves less than this in the quiet time rests as well
constexpr float longestStep = .6f; // not from retail: five passes are too few for some rigs in a whole thirtieth
constexpr uint32_t maxPasses = 10; // "Physics/Max TSI iterations"
constexpr uint32_t maxContacts = 32;
constexpr float sameContact = 10.f;
// Of who lies on the ground. 0x76F300, 0xE0E974
constexpr float flatEnough = .70710677f, calmTime = 5.f * 30.f, giveUpTime = 60.f * 30.f;
constexpr uint32_t startLying = 5, stopLying = 2;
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
	static uint32_t lastId;
	made->id = ++lastId;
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
	const auto steps = PrepareRagdollStepsFromSeconds(clock, seconds);
	std::vector<Hit> hits;
	std::vector<uint32_t> island(entries.size());
	std::vector<float> times;
	for (uint32_t step = 0; step < steps.count; ++step)
		if (const float time = steps.duration[step]; time > 0.f) {
			const auto pieces = size_t(std::ceil(time / longestStep));
			times.insert(times.end(), pieces, time / float(pieces));
		}
	for (const float time : times) {
		FindHits(time, entries, hits);
		for (const auto& entry : entries)
			if (!entry.simulation->asleep)
				entry.simulation->Prepare(time, *entry.ground);

		// Rigs that touch are solved as one. Those asleep are part of the world.
		for (uint32_t i = 0; i < island.size(); ++i)
			island[i] = i;
		for (const Hit& hit : hits)
			if (!entries[hit.first].simulation->asleep && !entries[hit.second].simulation->asleep) {
				const uint32_t from = island[hit.second], to = island[hit.first];
				std::replace(island.begin(), island.end(), std::max(from, to), std::min(from, to));
			}
		for (uint32_t i = 0; i < island.size(); ++i)
			if (island[i] == i && !entries[i].simulation->asleep)
				SolveIsland(time, entries, island, i, hits);
		for (const auto& entry : entries)
			entry.simulation->jolted = false;
	}
}

void RagdollSimulation::FindHits(float time, std::span<const StepEntry> entries, std::vector<Hit>& hits) {
	hits.clear();
	if (entries.size() < 2)
		return;
	struct Bounds { RagdollVector min, max; };
	std::vector<Bounds> bounds(entries.size(), {{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}});
	for (size_t rig = 0; rig < bounds.size(); ++rig) {
		const auto& sim = *entries[rig].simulation;
		for (uint32_t body = 0; body < sim.NumBodies(); ++body)
			for (size_t axis = 0; axis < 3; ++axis) {
				bounds[rig].min[axis] = std::min(bounds[rig].min[axis], sim.bodies[body].position[axis] - sim.parts[body].reach);
				bounds[rig].max[axis] = std::max(bounds[rig].max[axis], sim.bodies[body].position[axis] + sim.parts[body].reach);
			}
	}
	// Resting loads are carried without waking who is below. Closing faster than
	// gravity makes it in a step wakes them, and everyone asleep that they touch.
	const float wakeSpeed = gravity * time + 1.f;
	for (bool woke = true; woke;) {
		woke = false;
		hits.clear();
		for (uint32_t second = 1; second < entries.size(); ++second)
			for (uint32_t first = 0; first < second; ++first) {
				auto &left = *entries[first].simulation, &right = *entries[second].simulation;
				bool overlap = !left.asleep || !right.asleep;
				for (size_t axis = 0; axis < 3; ++axis)
					overlap = overlap && bounds[first].min[axis] <= bounds[second].max[axis] && bounds[second].min[axis] <= bounds[first].max[axis];
				if (!overlap)
					continue;
				for (uint32_t i = 0; i < left.NumBodies(); ++i)
					for (uint32_t j = 0; j < right.NumBodies(); ++j) {
						const RagdollImpulseBody &a = left.bodies[i], &b = right.bodies[j];
						const auto contact = FindPairContact(left.parts[i], a, right.parts[j], b);
						if (contact.separation >= 0.f)
							continue;
						hits.push_back({first, second, i, j, contact});
						if (!left.asleep && !right.asleep)
							continue;
						const RagdollVector normal {contact.normal.x, contact.normal.y, contact.normal.z};
						const RagdollVector point {contact.position.x, contact.position.y, contact.position.z};
						const auto speed = [&](const RagdollImpulseBody& body) {
							const auto turn = RagdollCross({body.motion[4], body.motion[5], body.motion[6]}, plus(point, body.position, -1.f));
							return RagdollDot(plus({body.motion[0], body.motion[1], body.motion[2]}, turn), normal);
						};
						if (left.jolted || right.jolted || speed(b) - speed(a) < -wakeSpeed) {
							left.Wake();
							right.Wake();
							woke = true;
						}
					}
			}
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

void RagdollSimulation::AddPairRows(StepRows& to, const PairContact& pair, bool slides, std::span<const PairTouch> before, std::vector<PairTouch>& after) {
	RagdollVector normal {pair.contact.normal.x, pair.contact.normal.y, pair.contact.normal.z};
	const RagdollVector position = plus({pair.contact.position.x, pair.contact.position.y, pair.contact.position.z}, normal, pair.contact.separation * .5f);
	const Part &a = *pair.firstPart, &b = *pair.secondPart;
	const auto firstArm = plus(position, pair.first->position, -1.f), secondArm = plus(position, pair.second->position, -1.f);
	const auto build = [&](const RagdollVector& along) {
		RagdollImpulseRow row;
		if (pair.secondIndex < 0) // the second one is asleep
			BuildRagdollContactRow(row, uint32_t(pair.firstIndex), firstArm, {-along[0], -along[1], -along[2]});
		else if (pair.firstIndex < 0)
			BuildRagdollContactRow(row, uint32_t(pair.secondIndex), secondArm, along);
		else
			BuildRagdollPairContactRow(row, uint32_t(pair.firstIndex), uint32_t(pair.secondIndex), firstArm, secondArm, along);
		return row;
	};
	// Retail 0x4FA330 matches nearby contacts. The pair and the normal keep separate ones from sharing a force.
	RagdollVector force {};
	for (const PairTouch& touch : before) {
		if (touch.other != pair.other || touch.key != pair.key)
			continue;
		const auto offset = plus(position, touch.position, -1.f);
		if (RagdollDot(offset, offset) < sameContact * sameContact && RagdollDot(normal, touch.normal) > .95f)
			force = touch.force;
		break;
	}
	RagdollImpulseRow row = build(normal);
	row.lower = 0.f;
	row.upper = 3.402823466e38f;
	row.impulse = std::max(RagdollDot(force, normal), 0.f);
	PairTouch touch {pair.other, pair.key, uint32_t(to.rows.size()), position, normal, {}, {}};
	to.rows.push_back(row);
	to.goals.push_back({std::min(pair.contact.separation + contactAllowance, 0.f), 0.f});
	const float friction = slides ? std::min(a.friction, b.friction) : 0.f;
	if (friction > 0.f && RagdollContactTangents(normal, touch.tangents[0], touch.tangents[1])) {
		// Retail prepares a friction limit from the available load
		// and cached normal forces before solving (0x4FABD0).
		const float initial = friction * std::min(a.mass, b.mass) * gravity;
		const float budget = row.impulse > 0.f ? std::min(initial * 4.f, friction * row.impulse) : initial;
		for (const auto& tangent : touch.tangents) {
			RagdollImpulseRow slide = build(tangent);
			slide.lower = -budget;
			slide.upper = budget;
			slide.impulse = std::clamp(RagdollDot(force, tangent), -budget, budget);
			to.rows.push_back(slide);
			to.goals.push_back({});
		}
	}
	after.push_back(touch);
}

void RagdollSimulation::KeepPairForces(std::span<PairTouch> touches, std::span<const RagdollImpulseRow> rows) {
	for (auto& touch : touches) {
		touch.force = plus({}, touch.normal, rows[touch.firstRow].impulse);
		if (RagdollDot(touch.tangents[0], touch.tangents[0]) > 0.f)
			for (size_t t = 0; t < touch.tangents.size(); ++t)
				touch.force = plus(touch.force, touch.tangents[t], rows[touch.firstRow + 1 + t].impulse);
	}
}

void RagdollSimulation::Prepare(float time, const RagdollGround& ground) { // 0x511BE0
	const uint32_t count = NumBodies();
	previous = bodies; // for when something goes wrong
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

	external.fill({});
	std::array<std::array<float, 9>, maxBodies> inverse;
	for (uint32_t i = 0; i < count; i++) { // 0x512AF0
		inverse[i] = RotateRagdollInertia(parts[i].inverseInertia, bodies[i].orientation);
		masses[i] = {1.f / parts[i].mass, inverse[i]};
		external[i][2] = -gravity;
		const bool calm = lyingTime >= calmTime;
		DampRagdollBody(bodies[i], time, calm ? 1.f : linearDamping, calm ? 1.f : angularDamping);
	}

	auto& [rows, goals] = own;
	rows.clear();
	goals.clear();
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
	made.clear();
	touches.resize(count);

	RagdollVector up {}; // sum of the normals of ground that isn't steep
	uint32_t touching = 0; // bodies on it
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
		bool onGround = false;
		for (const CollideContactPoint& contact : contacts)
			if (contact.normal.z > flatEnough) { // 0x76FB80
				up = plus(up, {contact.normal.x, contact.normal.y, contact.normal.z});
				onGround = true;
			}
		touching += onGround;
		const uint32_t groups = ReduceRagdollTerrainContacts(contacts, manifolds);
		for (uint32_t g = 0; g < groups; g++) { // 0x498740, 0x4FABD0
			const RagdollTerrainManifold& manifold = manifolds[g];
			RagdollTerrainPoint points[5];
			RagdollVector middle {};
			for (uint32_t p = 0; p < manifold.count; p++) {
				const auto& point = manifold.points[p];
				points[p].position = {point.position.x, point.position.y, point.position.z};
				points[p].separation = point.separation;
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
			// No more than what stops it now. That leaves out gravity, which Lie makes up for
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

	Lie(time, up, touching);

	nextPairTouches.clear();
	if (selfContacts != SelfContacts::Disabled)
		for (uint32_t second = 1; second < count; ++second)
			for (uint32_t first = 0; first < second; ++first) {
				if (parts[second].excludedPairs & (uint32_t(1) << first))
					continue;
				const auto contact = FindPairContact(parts[first], bodies[first], parts[second], bodies[second]);
				if (contact.separation < 0.f)
					AddPairRows(own, {id, second * maxBodies + first, &parts[first], &parts[second], &bodies[first], &bodies[second],
						int32_t(first), int32_t(second), contact}, selfContacts == SelfContacts::Friction, pairTouches, nextPairTouches);
			}
}

// Keeps who lies on a slope or on stairs from sliding down, and calms them after a while. 0x76F300
void RagdollSimulation::Lie(float time, const RagdollVector& up, uint32_t numTouching) {
	if (numTouching >= startLying)
		lying = true;
	else if (numTouching <= stopLying)
		lying = false;
	if (!lying) {
		lyingTime = 0.f;
		return;
	}
	if (up[2] > 0.f)
		for (uint32_t i = 0; i < NumBodies(); i++)
			for (uint32_t k = 0; k < 2; k++)
				external[i][k] -= gravity * up[k] / up[2];
	if (lyingTime < calmTime && lyingTime + time >= calmTime)
		for (RagdollImpulseBody& body : bodies)
			body.motion = {};
	lyingTime += time;
}

void RagdollSimulation::SolveIsland(float time, std::span<const StepEntry> entries, std::span<const uint32_t> island, uint32_t which, std::span<const Hit> hits) {
	std::vector<RagdollImpulseMass> masses;
	std::vector<RagdollImpulseBody> bodies, solved; // the solved ones are accelerations
	std::vector<std::array<float, 8>> external;
	StepRows all;
	std::vector<uint32_t> firstBody(entries.size()), firstRow(entries.size());
	uint32_t passes = 0;
	for (uint32_t i = which; i < entries.size(); ++i) {
		const auto& sim = *entries[i].simulation;
		if (island[i] != which)
			continue;
		const uint32_t base = firstBody[i] = uint32_t(bodies.size()), count = sim.NumBodies();
		firstRow[i] = uint32_t(all.rows.size());
		bodies.insert(bodies.end(), sim.bodies.begin(), sim.bodies.end());
		masses.insert(masses.end(), sim.masses.begin(), sim.masses.begin() + count);
		external.insert(external.end(), sim.external.begin(), sim.external.begin() + count);
		for (RagdollImpulseRow row : sim.own.rows) {
			row.second += base;
			if (row.first >= 0)
				row.first += int32_t(base);
			all.rows.push_back(row);
		}
		all.goals.insert(all.goals.end(), sim.own.goals.begin(), sim.own.goals.end());
		passes = std::max(passes, sim.passes);
	}
	std::vector<PairTouch> between;
	for (const Hit& hit : hits) {
		const auto &a = *entries[hit.first].simulation, &b = *entries[hit.second].simulation;
		if ((a.asleep || island[hit.first] != which) && (b.asleep || island[hit.second] != which))
			continue;
		AddPairRows(all, {a.id, (b.id * maxBodies + hit.secondBody) * maxBodies + hit.firstBody,
			&a.parts[hit.firstBody], &b.parts[hit.secondBody], &a.bodies[hit.firstBody], &b.bodies[hit.secondBody],
			a.asleep ? -1 : int32_t(firstBody[hit.first] + hit.firstBody), b.asleep ? -1 : int32_t(firstBody[hit.second] + hit.secondBody),
			hit.contact}, false, b.otherTouches, between);
	}

	solved.resize(bodies.size());
	for (size_t i = 0; i < all.rows.size(); i++) { // 0x5121B0, 0x512650, 0x512530
		RagdollImpulseRow& row = all.rows[i];
		PrepareRagdollImpulseRow(row, masses, 1.f, row.softness);
		if (!PrepareRagdollRowBias(row, bodies, external, time, all.goals[i].error, all.goals[i].speed, errorReduction))
			row.inverseEffectiveMass = row.impulse = 0.f;
		for (uint32_t lane = 0; lane < 8 && row.impulse != 0.f; lane++) {
			if (row.first >= 0)
				solved[row.first].motion[lane] += row.responseFirst[lane] * row.impulse;
			solved[row.second].motion[lane] += row.responseSecond[lane] * row.impulse;
		}
	}
	SolveRagdollImpulseRows(solved, all.rows, passes);

	KeepPairForces(between, all.rows);
	bool rests = true;
	for (uint32_t i = which; i < entries.size(); ++i) {
		auto& sim = *entries[i].simulation;
		if (island[i] != which)
			continue;
		sim.otherTouches.clear();
		for (const PairTouch& touch : between)
			if (touch.key / (maxBodies * maxBodies) == sim.id)
				sim.otherTouches.push_back(touch);
		sim.Finish(time, {all.rows.data() + firstRow[i], sim.own.rows.size()}, {solved.data() + firstBody[i], sim.NumBodies()});
		rests = rests && sim.sleeps && (std::max(sim.quiet, sim.steady) >= quietTime || sim.lyingTime >= giveUpTime);
	}
	for (uint32_t i = which; i < entries.size() && rests; ++i)
		if (island[i] == which)
			entries[i].simulation->Sleep();
}

void RagdollSimulation::Finish(float time, std::span<const RagdollImpulseRow> rows, std::span<const RagdollImpulseBody> solved) {
	KeepPairForces(nextPairTouches, rows);
	pairTouches.swap(nextPairTouches);
	for (size_t i = 0; i < joints.size() * 6; i++)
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

	bool sane = true, still = true;
	for (uint32_t i = 0; i < NumBodies(); i++) { // 0x513480
		RagdollImpulseBody& body = bodies[i];
		ApplyRagdollSolvedAcceleration(body, external[i], solved[i], time);
		cap(&body.motion[0], maxSpeed);
		cap(&body.motion[4], maxTurn);
		Integrate(i, time);
		for (float value : body.motion)
			sane = sane && std::isfinite(value);
		sane = sane && finite(body.position);
		const auto& m = body.motion;
		still = still && m[0] * m[0] + m[1] * m[1] + m[2] * m[2] < sleepLinear * sleepLinear &&
			m[4] * m[4] + m[5] * m[5] + m[6] * m[6] < sleepAngular * sleepAngular;
	}
	age += time;
	quiet = still ? quiet + time : 0.f;
	steady += time;
	for (uint32_t i = 0; i < NumBodies(); i++) {
		const RagdollVector off = plus(bodies[i].position, restedAt[i], -1.f);
		if (RagdollDot(off, off) <= restDistance * restDistance)
			continue;
		for (uint32_t k = 0; k < NumBodies(); k++)
			restedAt[k] = bodies[k].position;
		steady = 0.f;
		break;
	}
	if (!sane) { // stops, and forgets the forces that did this in case something wakes it
		bodies = previous;
		for (RagdollJoint& joint : joints)
			joint.impulses = {};
		for (auto& list : touches)
			list.clear();
		pairTouches.clear();
		otherTouches.clear();
		Sleep();
	}
}

void RagdollSimulation::Sleep() {
	asleep = true;
	for (RagdollImpulseBody& body : bodies)
		body.motion = {};
}

void RagdollSimulation::Wake() {
	jolted = jolted || asleep;
	asleep = false;
	quiet = steady = lyingTime = 0.f;
	lying = false;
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
