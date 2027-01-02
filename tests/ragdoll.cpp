#include <cmath>
#include <cstdio>
#include <span>
#include <cstdlib>
#include <cstring>
#include "cdcAnim/Ragdoll.h"

using namespace cdc;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)

namespace {

constexpr float meter = 316.05f;
constexpr uint32_t numBones = 12;
// A made-up person: hips, chest, head, two arms of two parts, two legs of two parts and a foot
constexpr int32_t parents[numBones] {-1, 0, 1, 2, 2, 4, 2, 6, 1, 8, 1, 10};
constexpr RagdollVector pivots[numBones] {{0, 0, 0}, {0, 0, 300}, {0, 0, 90}, {0, 0, 90}, {60, 0, 60}, {80, 0, 0}, {-60, 0, 60}, {-80, 0, 0},
	{30, 0, -10}, {0, 0, -140}, {-30, 0, -10}, {0, 0, -140}};

RagdollBody part(uint16_t bone, int32_t parent, Vector end, float mass, float radius, uint32_t joint, Vector axis, std::array<float, 5> angles) {
	RagdollBody body;
	body.bone = body.startBone = body.endBone = bone;
	body.parent = parent;
	body.endOffset = end;
	body.mass = mass;
	body.radius = radius;
	body.joint = joint;
	body.jointAxisA = axis;
	body.angles = angles;
	body.jointAxisParameter = 50;
	body.bodyParameter3C = .7f;
	return body;
}

RagdollVariant person() {
	RagdollVariant rig;
	rig.massScale = 100;
	rig.inertiaScale = 3;
	rig.linearDamping = .01f, rig.angularDamping = .05f;
	rig.sleepLinearSpeed = .5f, rig.sleepAngularSpeed = .01f;
	rig.passes = 10;
	rig.frictionScale = 4;
	rig.warmStart = 1;
	rig.bodies = {
		part(1, -1, {0, 0, 90, 0}, 12, 25, 0, {}, {}),
		part(2, 0, {0, 0, 80, 0}, 25, 30, 3, {0, 0, 1, 0}, {-10, 10, 0, 0, 30}),
		part(3, 1, {0, 0, 50, 0}, 5, 25, 3, {0, 0, 1, 0}, {-30, 30, 0, 0, 30}),
		part(4, 1, {80, 0, 0, 0}, 3, 11, 3, {1, 0, -.5f, 0}, {-45, 45, 0, 0, 70}),
		part(5, 3, {80, 0, 0, 0}, 2, 10, 1, {0, 0, 1, 0}, {0, 120, 0, 0, 0}),
		part(6, 1, {-80, 0, 0, 0}, 3, 11, 3, {-1, 0, -.5f, 0}, {-45, 45, 0, 0, 70}),
		part(7, 5, {-80, 0, 0, 0}, 2, 10, 2, {0, 0, 1, 0}, {-120, 0, -20, 20, 0}),
		part(8, 0, {0, 0, -140, 0}, 10, 18, 3, {.05f, -.2f, -1, 0}, {-20, 40, 0, 0, 40}),
		part(9, 7, {0, 0, -130, 0}, 4, 16, 1, {1, 0, 0, 0}, {-120, 0, 0, 0, 0}),
		part(10, 0, {0, 0, -140, 0}, 10, 18, 3, {-.05f, -.2f, -1, 0}, {-40, 20, 0, 0, 40}),
		part(11, 9, {0, 0, -130, 0}, 4, 16, 1, {1, 0, 0, 0}, {-120, 0, 0, 0, 0}),
	};
	for (uint32_t i : {0u, 1u}) {
		rig.bodies[i].box = 1;
		rig.bodies[i].secondRadius = 45;
	}
	rig.bodies[6].jointAxisB = {0, -1, 0, 0};
	return rig;
}

Matrix at(const RagdollVector& p) {
	Matrix m {};
	m.m[0][0] = m.m[1][1] = m.m[2][2] = m.m[3][3] = 1;
	for (uint32_t i = 0; i < 3; i++)
		m.m[3][i] = p[i];
	return m;
}

struct World {
	CollisionBodyGeometry solid;
	void quad(Vector a, Vector b, Vector c, Vector d) {
		solid.triangles.push_back({{{a, b, c}}, 0, CollisionHit::noSegment});
		solid.triangles.push_back({{{a, c, d}}, 0, CollisionHit::noSegment});
	}
	void floor(float x0, float x1, float z0, float z1) { quad({x0, -3000, z0, 0}, {x1, -3000, z1, 0}, {x1, 3000, z1, 0}, {x0, 3000, z0, 0}); }
	RagdollGround ground() const { return [this](VectorArg, VectorArg, CollisionBodyGeometry& out) { out = solid; }; }
};

struct Fallen {
	Matrix bones[numBones];
	float seconds = 0, lowest = INFINITY, apart = 0;
	bool settled = false;
};

// How far a capsule or box would be off its parent
float anchorError(const RagdollSimulation& simulation) {
	float worst = 0;
	for (const RagdollJoint& joint : simulation.GetJoints()) {
		const auto &p = simulation.GetBody(joint.parent), &c = simulation.GetBody(joint.child);
		const auto a = RotateRagdollVector(p.orientation, joint.parentPivot), b = RotateRagdollVector(c.orientation, joint.childPivot);
		for (uint32_t i = 0; i < 3; i++)
			worst = std::fmax(worst, std::fabs(p.position[i] + a[i] - c.position[i] - b[i]));
	}
	return worst;
}

Fallen drop(const RagdollVariant& rig, RagdollGround ground, float frame, RagdollVector start = {0, 0, 0}, float x = 1, float y = 0) {
	Matrix pose[numBones];
	uint32_t up[numBones];
	RagdollVector world[numBones];
	for (uint32_t i = 0; i < numBones; i++) {
		up[i] = uint32_t(parents[i]);
		for (uint32_t k = 0; k < 3; k++)
			world[i][k] = pivots[i][k] + (i ? world[parents[i]][k] : start[k]);
		pose[i] = at(world[i]);
	}
	Ragdoll fall(x, y, &rig);
	fall.SetGround(std::move(ground));
	Fallen out;
	std::memcpy(out.bones, pose, sizeof(pose));
	fall.Apply(out.bones, up, numBones, {start[0], start[1], start[2], 0}, pivots);
	CHECK(fall.GetSimulation() && !fall.IsSettled());
	for (uint32_t i = 0; i < numBones; i++) // nothing jumps when it starts
		for (uint32_t k = 0; k < 3; k++)
			CHECK(std::fabs(out.bones[i].m[3][k] - pose[i].m[3][k]) < .05f);
	while (!fall.IsSettled() && out.seconds < 40) {
		fall.Update(frame);
		out.seconds += frame;
		std::memcpy(out.bones, pose, sizeof(pose));
		fall.Apply(out.bones, nullptr, numBones, {start[0], start[1], start[2], 0});
		for (const Matrix& bone : out.bones) {
			if (&bone != out.bones) // the root has no body and turns with the hips
				out.lowest = std::fmin(out.lowest, bone.m[3][2]);
			for (uint32_t axis = 0; axis < 3; axis++) {
				const float *v = bone.m[axis];
				CHECK(std::fabs(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] - 1) < .001f);
			}
		}
		if (out.seconds > 1)
			out.apart = std::fmax(out.apart, anchorError(*fall.GetSimulation()));
	}
	out.settled = fall.IsSettled();
	std::printf("fall %.3f: %.1f s settled %d, head %.0f %.0f %.0f, hips %.0f %.0f %.0f, lowest %.1f, apart %.1f\n", frame, out.seconds, out.settled,
		out.bones[3].m[3][0], out.bones[3].m[3][1], out.bones[3].m[3][2], out.bones[1].m[3][0], out.bones[1].m[3][1], out.bones[1].m[3][2], out.lowest, out.apart);
	return out;
}

void joints() {
	RagdollImpulseBody bodies[2];
	bodies[1].position = {0, 0, 100};
	const auto make = [&](RagdollJointKind kind, RagdollVector a, RagdollVector b, RagdollVector along) {
		RagdollJoint joint;
		joint.kind = kind, joint.child = 1;
		joint.minimum[0] = joint.minimum[1] = -.5f, joint.maximum[0] = joint.maximum[1] = .5f;
		joint.coneAngle = .6f, joint.force = 7;
		CHECK(SetupRagdollJoint(joint, {0, 0, 50}, bodies[0].position, bodies[1].position, a, b, along));
		return joint;
	};
	const auto turned = [&](RagdollVector axis, float angle) {
		RagdollImpulseBody body = bodies[1];
		body.orientation = {axis[0] * std::sin(angle / 2), axis[1] * std::sin(angle / 2), axis[2] * std::sin(angle / 2), std::cos(angle / 2)};
		const auto arm = RotateRagdollVector(body.orientation, {0, 0, 50});
		body.position = {arm[0], arm[1], 50 + arm[2]};
		return body;
	};
	const RagdollVector x {1, 0, 0}, y {0, 1, 0}, z {0, 0, 1};
	for (RagdollJointKind kind : {RagdollJointKind::Hinge, RagdollJointKind::TwoAxes, RagdollJointKind::Cone, RagdollJointKind::Free}) {
		const auto joint = make(kind, kind == RagdollJointKind::Cone ? z : x, y, z);
		const auto rows = BuildRagdollJointRows(joint, bodies[0], bodies[1]);
		for (const auto& row : rows) CHECK(std::fabs(row.error) < 1e-4f && row.row.lower < 0 && row.row.upper > 0);
	}
	const auto hinge = make(RagdollJointKind::Hinge, x, y, z);
	// Each limit pulls back: the error has the sign of the turn about the axis of the row, and one side is open
	for (float angle : {-.9f, .9f}) {
		auto rows = BuildRagdollJointRows(hinge, bodies[0], turned(x, angle));
		CHECK(rows[5].error * angle > 0 && std::fabs(std::fabs(rows[5].error) - .4f + .035f) < .001f);
		CHECK((angle > 0 ? rows[5].row.lower : -rows[5].row.upper) < -1e30f && std::fabs(rows[5].row.jacobianSecond[4] - 1) < .001f);
		CHECK(std::fabs(rows[3].error) < .001f && std::fabs(rows[4].error) < .001f);
		rows = BuildRagdollJointRows(hinge, bodies[0], turned(x, angle), .5f); // wide open
		CHECK(rows[5].error == 0 && rows[5].row.upper == 7);
	}
	// Turned off the axis: the rows turn it back
	for (const auto& axis : {y, z}) {
		const auto body = turned(axis, .2f);
		const auto rows = BuildRagdollJointRows(hinge, bodies[0], body);
		float back = 0;
		for (uint32_t i : {3u, 4u})
			for (uint32_t k = 0; k < 3; k++)
				back += rows[i].error * rows[i].row.jacobianSecond[4 + k] * axis[k];
		CHECK(back > .01f); // the error grows with the turn
	}
	const auto two = make(RagdollJointKind::TwoAxes, x, y, z);
	CHECK(BuildRagdollJointRows(two, bodies[0], turned(x, .9f))[4].error > .3f && BuildRagdollJointRows(two, bodies[0], turned(x, -.9f))[4].error < -.3f);
	CHECK(BuildRagdollJointRows(two, bodies[0], turned(y, .9f))[5].error > .3f && BuildRagdollJointRows(two, bodies[0], turned(y, -.9f))[5].error < -.3f);
	{
		const auto rows = BuildRagdollJointRows(two, bodies[0], turned(z, .2f));
		CHECK(rows[3].error * rows[3].row.jacobianSecond[6] > .01f);
	}
	const auto cone = make(RagdollJointKind::Cone, z, y, z);
	for (const auto& axis : {x, y}) {
		const auto rows = BuildRagdollJointRows(cone, bodies[0], turned(axis, .9f));
		CHECK(rows[3].error < -.1f && rows[3].row.lower == 0 && rows[3].row.upper > 1e30f);
		float leans = 0; // the axis is the way back
		for (uint32_t k = 0; k < 3; k++) leans += rows[3].row.jacobianSecond[4 + k] * axis[k];
		CHECK(leans < -.99f);
		CHECK(BuildRagdollJointRows(cone, bodies[0], turned(axis, .4f))[3].error == 0);
	}
	CHECK(BuildRagdollJointRows(cone, bodies[0], turned(z, .9f))[4].error > .3f && BuildRagdollJointRows(cone, bodies[0], turned(z, -.9f))[4].error < -.3f);
	RagdollJoint bad;
	bad.kind = RagdollJointKind::Hinge;
	CHECK(!SetupRagdollJoint(bad, {}, {}, {}, {}, {}, {}));
	bad.kind = RagdollJointKind::TwoAxes;
	CHECK(!SetupRagdollJoint(bad, {}, {}, {}, x, x, {}));
}

void falls() {
	const RagdollVariant rig = person();
	World flat;
	flat.floor(-3000, 3000, 0, 0);
	for (float frame : {1 / 144.f, 1 / 60.f, 1 / 30.f, 1 / 12.f}) {
		const Fallen end = drop(rig, flat.ground(), frame);
		CHECK(end.settled && end.bones[3].m[3][2] < .5f * meter && end.bones[1].m[3][2] < .4f * meter);
		CHECK(end.lowest > -15 && end.apart < 15);
		CHECK(std::fabs(end.bones[1].m[3][0]) < 2 * meter && std::fabs(end.bones[1].m[3][1]) < 2 * meter);
	}
	drop(rig, nullptr, 1 / 60.f); // a flat floor without a world

	World slope;
	slope.floor(-3000, 3000, 3000 * .1f, -3000 * .1f);
	const Fallen down = drop(rig, slope.ground(), 1 / 60.f);
	CHECK(down.settled && down.bones[1].m[3][2] > -.1f * down.bones[1].m[3][0] - 15);
	World steep; // they creep there, like in retail, but don't slide off
	steep.floor(-6000, 6000, 6000 * .364f, -6000 * .364f);
	const Fallen creeps = drop(rig, steep.ground(), 1 / 60.f);
	CHECK(creeps.bones[1].m[3][2] > -.364f * creeps.bones[1].m[3][0] - 15 && creeps.bones[1].m[3][0] < 5 * meter);

	World stairs;
	for (int i = 0; i < 12; i++) {
		const float x = i * 90.f - 60, z = i * -55.f;
		stairs.floor(i ? x : -3000, x + 90, z, z);
		stairs.quad({x + 90, -3000, z, 0}, {x + 90, -3000, z - 55, 0}, {x + 90, 3000, z - 55, 0}, {x + 90, 3000, z, 0});
	}
	stairs.floor(12 * 90 - 60, 6000, -12 * 55, -12 * 55);
	const Fallen stumbled = drop(rig, stairs.ground(), 1 / 60.f);
	CHECK(stumbled.lowest > -12 * 55 - 15 && stumbled.bones[1].m[3][0] < 1100 + 2 * meter); // they creep on stairs too, and only some come to rest

	// From high up through nothing but one thin face
	const Fallen deep = drop(rig, flat.ground(), 1 / 30.f, {0, 0, 20 * meter});
	CHECK(deep.settled && deep.lowest > -40 && deep.bones[1].m[3][2] > -15);

	World pole = flat; // a lying one, belongs to an object
	CollideShape shape {};
	shape.center = {150, 0, 40, 0};
	shape.axes[0].x = shape.axes[1].z = 1, shape.axes[2].y = -1;
	shape.half[2] = 400, shape.radius = 40;
	pole.solid.shapes.push_back({shape, 7, 0});
	CHECK(drop(rig, pole.ground(), 1 / 60.f).lowest > -15);

	RagdollVariant placed = rig;
	placed.bodiesPlaceBones = true;
	CHECK(drop(placed, flat.ground(), 1 / 60.f).settled);
}

// Two whole people who touch come to rest with their joints in place
void together() {
	const RagdollVariant rig = person();
	World flat;
	flat.floor(-3000, 3000, 0, 0);
	const auto ground = flat.ground();
	const auto make = [&](float x, float y, float lean) {
		std::vector<RagdollVector> built(numBones);
		std::vector<RagdollSimulation::Pose> now(numBones);
		for (uint32_t i = 0; i < numBones; i++) {
			for (uint32_t k = 0; k < 3; k++)
				built[i][k] = pivots[i][k] + (i ? built[parents[i]][k] : 0.f);
			now[i] = {{built[i][0] + x, built[i][1] + y, built[i][2]}, {0, 0, 0, 1}};
		}
		auto made = RagdollSimulation::Make(rig, built, now, {}, 0, RagdollSimulation::SelfContacts::Normal);
		CHECK(made);
		for (uint32_t i = 0; i < made->NumBodies(); i++)
			made->Push(i, {made->GetBody(i).position[2] * lean, 0, 0});
		return made;
	};
	for (float frame : {1 / 60.f, 1 / 30.f})
		for (bool sleeps : {false, true})
			for (float y : {0.f, 30.f}) {
				auto first = make(0, 0, .012f);
				RagdollStepState clock;
				const auto run = [&](std::span<const RagdollSimulation::StepEntry> who) {
					float seconds = 0, apart = 0;
					bool asleep = false;
					while (!asleep && seconds < 30) {
						RagdollSimulation::StepTogether(frame, clock, who);
						seconds += frame;
						asleep = true;
						for (const auto& entry : who) {
							asleep = asleep && entry.simulation->IsAsleep();
							if (seconds > 2)
								apart = std::fmax(apart, anchorError(*entry.simulation));
							for (uint32_t i = 0; i < entry.simulation->NumBodies(); i++)
								CHECK(entry.simulation->GetBody(i).position[2] > -15);
						}
					}
					std::printf("together %.3f: %zu at %.0f, %.1f s asleep %d, apart %.1f\n", frame, who.size(), y, seconds, asleep, apart);
					CHECK(asleep && apart < 20);
				};
				const RagdollSimulation::StepEntry alone[] {{first.get(), &ground}};
				if (sleeps)
					run(alone);
				auto second = sleeps ? make(first->GetBody(0).position[0] - 250, y, .012f) : make(300, y, -.012f);
				const RagdollSimulation::StepEntry both[] {{first.get(), &ground}, {second.get(), &ground}};
				run(both);
			}
}

void malformed() {
	std::vector<RagdollVector> built(numBones);
	for (uint32_t i = 1; i < numBones; i++)
		for (uint32_t k = 0; k < 3; k++)
			built[i][k] = built[parents[i]][k] + pivots[i][k];
	std::vector<RagdollSimulation::Pose> now(numBones);
	for (uint32_t i = 0; i < numBones; i++) now[i] = {built[i], {0, 0, 0, 1}};
	const auto make = [&](auto change) {
		RagdollVariant rig = person();
		change(rig);
		return RagdollSimulation::Make(rig, built, now, {}, 0) != nullptr;
	};
	CHECK(make([](auto&) {}));
	CHECK(!make([](auto& rig) { rig.bodies.clear(); }));
	CHECK(!make([](auto& rig) { rig.bodies.resize(25, rig.bodies[1]); }));
	CHECK(!make([](auto& rig) { rig.bodies[3].mass = 0; }));
	CHECK(!make([](auto& rig) { rig.bodies[3].radius = -1; }));
	CHECK(!make([](auto& rig) { rig.bodies[3].bone = numBones; rig.bodies[3].startBone = numBones; }));
	CHECK(!make([](auto& rig) { rig.bodies[3].parent = 3; }));
	CHECK(!make([](auto& rig) { rig.bodies[3].parent = -1; }));
	CHECK(!make([](auto& rig) { rig.bodies[4].jointAxisA = {}; }));
	CHECK(!make([](auto& rig) { rig.massScale = NAN; }));
	CHECK(!make([](auto& rig) { rig.radiusScale = INFINITY; }));
	now[4].rotation = {0, 0, 0, 0};
	CHECK(!make([](auto&) {}));
	now[4].rotation = {0, 0, 0, 1};

	// Speed from the animation, and nonsense that stops instead of spreading
	auto before = now;
	for (auto& pose : before) pose.position[0] -= 10;
	auto fall = RagdollSimulation::Make(person(), built, now, before, 1 / 30.f);
	CHECK(fall && std::fabs(fall->GetBody(2).motion[0] - 10) < .01f && std::fabs(fall->GetBody(2).motion[5]) < .001f);
	fall->Step(NAN, {});
	fall->Step(-1, {});
	fall->Push(99, {1, 1, 1});
	fall->Push(0, {NAN, 0, 0});
	CHECK(std::fabs(fall->GetBody(2).position[0] - now[3].position[0]) < .01f);
	fall->Step(.1f, [](VectorArg, VectorArg, CollisionBodyGeometry& out) {
		out.triangles.push_back({{{{NAN, 0, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}}}, 0, 0});
		out.triangles.push_back({{{{0, 0, 300, 0}, {0, 0, 300, 0}, {0, 0, 300, 0}}}, 0, 0});
	});
	for (uint32_t i = 0; i < fall->NumBodies(); i++)
		CHECK(std::isfinite(fall->GetBody(i).position[2]));
}

}

int main() {
	RagdollImpulseRow pair;
	BuildRagdollPairContactRow(pair, 0, 1, {0, 2, 0}, {0, 3, 0}, {1, 0, 0});
	CHECK(pair.first == 0 && pair.second == 1 && pair.lower == 0.f && pair.upper > 0.f);
	CHECK(pair.jacobianFirst[0] == -1.f && pair.jacobianSecond[0] == 1.f);
	CHECK(pair.jacobianFirst[6] == 2.f && pair.jacobianSecond[6] == -3.f);

	// One sibling overlaps its parent at runtime. The siblings only overlap each
	// other after posing, so the self-contact filter keeps that pair.
	RagdollVariant rig;
	rig.bodies = {part(0, -1, {0, 0, 40, 0}, 3, 10, 0, {}, {}),
		part(1, 0, {0, 0, 40, 0}, 3, 10, 0, {}, {}),
		part(2, 0, {0, 0, 40, 0}, 3, 10, 0, {}, {})};
	const RagdollVector built[] {{0, 0, 0}, {0, 0, 0}, {40, 0, 0}};
	RagdollSimulation::Pose poses[3];
	for (size_t i = 0; i < 3; ++i)
		poses[i] = {built[i], {0, 0, 0, 1}};
	poses[2].position[0] = 15.f;
	auto self = RagdollSimulation::Make(rig, built, poses, {}, 0.f, RagdollSimulation::SelfContacts::Normal);
	auto control = RagdollSimulation::Make(rig, built, poses, {}, 0.f);
	CHECK(self && control);
	const RagdollGround noGround = [](VectorArg, VectorArg, CollisionBodyGeometry&) {};
	self->Step(1 / 30.f, noGround);
	control->Step(1 / 30.f, noGround);
	CHECK(self->GetBody(0).motion[0] == 0.f);
	CHECK(self->GetBody(1).motion[0] < 0.f && self->GetBody(2).motion[0] > 0.f);
	CHECK(std::fabs(self->GetBody(1).motion[0] + self->GetBody(2).motion[0]) < .001f);
	CHECK(control->GetBody(1).motion[0] == 0.f && control->GetBody(2).motion[0] == 0.f);

	const RagdollVector overlappingBind[] {{0, 0, 0}, {0, 0, 0}, {15, 0, 0}};
	auto authoredOverlap = RagdollSimulation::Make(rig, overlappingBind, poses, {}, 0.f, RagdollSimulation::SelfContacts::Normal);
	CHECK(authoredOverlap);
	authoredOverlap->Step(1 / 30.f, noGround);
	CHECK(authoredOverlap->GetBody(1).motion[0] == 0.f && authoredOverlap->GetBody(2).motion[0] == 0.f);

	// Give the siblings different masses. Friction exchanges tangential momentum
	// and generates angular velocity where the surface force acts off-center.
	rig.bodies[2].mass = 6.f;
	auto friction = RagdollSimulation::Make(rig, built, poses, {}, 0.f, RagdollSimulation::SelfContacts::Friction);
	CHECK(friction);
	friction->Push(1, {4, 4, 0});
	friction->Step(1 / 30.f, noGround);
	const auto& first = friction->GetBody(1).motion;
	const auto& second = friction->GetBody(2).motion;
	CHECK(first[1] < 4.f && second[1] > 0.f);
	CHECK(std::fabs(first[1] + second[1] * 2.f - 4.f) < .001f);
	CHECK(std::fabs(first[6]) > .001f && std::fabs(second[6]) > .001f);
	friction->Step(1 / 30.f, noGround);
	CHECK(std::isfinite(friction->GetBody(1).motion[1]));

	// Drop a capsule onto a sleeping rig. Both use the same substep clock.
	World support;
	support.floor(-3000, 3000, 0, 0);
	const auto ground = support.ground();
	RagdollVariant single;
	single.bodies = {part(0, -1, {0, 0, 40, 0}, 3, 10, 0, {}, {})};
	single.sleepLinearSpeed = 1.f;
	single.sleepAngularSpeed = .05f;
	const RagdollVector origin[] {{0, 0, 0}};
	const RagdollSimulation::Pose bottom[] {{{0, 0, 10}, {0, 0, 0, 1}}};
	const RagdollSimulation::Pose top[] {{{0, 0, 150}, {0, 0, 0, 1}}};
	for (float step : {1 / 30.f, 1 / 60.f, 1 / 144.f}) {
		auto lower = RagdollSimulation::Make(single, origin, bottom, {}, 0.f);
		auto upper = RagdollSimulation::Make(single, origin, top, {}, 0.f);
		CHECK(lower && upper);
		for (uint32_t frame = 0; frame < 500 && !lower->IsAsleep(); ++frame)
			lower->Step(step, ground);
		CHECK(lower->IsAsleep());
		const RagdollSimulation::StepEntry stacked[] {{lower.get(), &ground}, {upper.get(), &ground}};
		RagdollStepState clock;
		bool woke = false;
		for (uint32_t frame = 0; frame < 1500 && (!woke || !lower->IsAsleep() || !upper->IsAsleep()); ++frame) {
			RagdollSimulation::StepTogether(step, clock, stacked);
			woke |= !lower->IsAsleep();
		}
		CHECK(woke && lower->IsAsleep() && upper->IsAsleep());
		CHECK(lower->GetBody(0).position[2] > 25.f);
		CHECK(upper->GetBody(0).position[2] - lower->GetBody(0).position[2] > 52.f);
		// Once the stack is quiet, idle contact leaves both rigs asleep.
		RagdollSimulation::StepTogether(step, clock, stacked);
		CHECK(lower->IsAsleep() && upper->IsAsleep());
	}

	const RagdollSimulation::Pose side[] {{{24, 0, 10}, {0, 0, 0, 1}}};
	auto left = RagdollSimulation::Make(single, origin, bottom, {}, 0.f);
	auto right = RagdollSimulation::Make(single, origin, side, {}, 0.f);
	CHECK(left && right);
	left->Push(0, {8, 0, 0});
	const RagdollSimulation::StepEntry airborne[] {{left.get(), &noGround}, {right.get(), &noGround}};
	RagdollStepState flightClock;
	for (uint32_t frame = 0; frame < 3; ++frame) // they meet in the first one
		RagdollSimulation::StepTogether(1 / 30.f, flightClock, airborne);
	CHECK(right->GetBody(0).motion[0] > 0.f);
	CHECK(std::fabs(left->GetBody(0).motion[0] + right->GetBody(0).motion[0] - 8.f) < .001f);

	// Who lies on someone doesn't stay in the air when that one is pushed away
	{
		auto lower = RagdollSimulation::Make(single, origin, bottom, {}, 0.f), upper = RagdollSimulation::Make(single, origin, top, {}, 0.f);
		const RagdollSimulation::StepEntry pile[] {{lower.get(), &ground}, {upper.get(), &ground}};
		RagdollStepState clock;
		for (uint32_t frame = 0; frame < 1500 && !(lower->IsAsleep() && upper->IsAsleep()); ++frame)
			RagdollSimulation::StepTogether(1 / 60.f, clock, pile);
		CHECK(lower->IsAsleep() && upper->IsAsleep() && upper->GetBody(0).position[2] > 75.f);
		lower->Push(0, {0, 40, 0});
		for (uint32_t frame = 0; frame < 1500 && !(lower->IsAsleep() && upper->IsAsleep()); ++frame)
			RagdollSimulation::StepTogether(1 / 60.f, clock, pile);
		CHECK(lower->IsAsleep() && upper->IsAsleep() && upper->GetBody(0).position[2] < 45.f);
	}

	joints();
	together();
	malformed();
	falls();
	std::puts("ragdoll tests passed");
}
