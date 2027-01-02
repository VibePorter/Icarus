#include "Ragdoll.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

namespace cdc {
namespace {
constexpr float step = 1.f / 120.f;
constexpr float gravity = 3100.f; // game units are approximately 316 per metre
constexpr float radius = 12.f;
constexpr uint32_t maxJoints = 512;
std::atomic_uint activeRagdolls {0};

bool finite(VectorArg p) {
	return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
Vector point(const Matrix& m) { return {m.m[3][0], m.m[3][1], m.m[3][2], 0.f}; }
Vector offsetPoint(const Matrix& bone, const Matrix& character, VectorArg offset) {
	// 0x510300/0x5112A0 add endpoint offsets to accumulated pose translations
	// before the shared character transform, not in each endpoint bone's basis.
	return {bone.m[3][0] + character.m[0][0]*offset.x + character.m[1][0]*offset.y + character.m[2][0]*offset.z,
	        bone.m[3][1] + character.m[0][1]*offset.x + character.m[1][1]*offset.y + character.m[2][1]*offset.z,
	        bone.m[3][2] + character.m[0][2]*offset.x + character.m[1][2]*offset.y + character.m[2][2]*offset.z, 0.f};
}
float length(VectorArg v) { return std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z); }
Vector cross(VectorArg a, VectorArg b) {
	return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x, 0.f};
}
float dot(VectorArg a, VectorArg b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
// Rotate a world-space vector from one bone direction to another, preserving twist.
Vector align(VectorArg value, VectorArg from, VectorArg to) {
	const float a = length(from), b = length(to);
	if (a < 0.001f || b < 0.001f) return value;
	const Vector u = from * (1.f/a), v = to * (1.f/b);
	const float c = std::clamp(dot(u,v), -1.f, 1.f);
	if (c > 0.9999f) return value;
	Vector axis = cross(u,v);
	float s = length(axis);
	if (s < 0.0001f) { // opposite directions: choose an axis at right angles
		axis = cross(u, std::fabs(u.z) < 0.9f ? Vector{0,0,1,0} : Vector{0,1,0,0});
		s = length(axis);
		axis = axis * (1.f/s);
		return axis*(2.f*dot(axis,value))+-value;
	}
	axis = axis * (1.f/s);
	return value*c + cross(axis,value)*s + axis*(dot(axis,value)*(1.f-c));
}
}

Ragdoll::Ragdoll(float x, float y, const RagdollVariant *rig, uint32_t variant) : variantIndex(variant) {
	const float n = std::hypot(x,y);
	directionX = n > 0.f ? x/n : 1.f;
	directionY = n > 0.f ? y/n : 0.f;
	if (rig) {
		this->variant = *rig;
		if (std::isfinite(rig->radiusScale) && rig->radiusScale > 0.f)
			radiusScale = rig->radiusScale;
	}
	activeRagdolls.fetch_add(1, std::memory_order_relaxed);
}

Ragdoll::~Ragdoll() { activeRagdolls.fetch_sub(1, std::memory_order_relaxed); }
uint32_t Ragdoll::ActiveCount() { return activeRagdolls.load(std::memory_order_relaxed); }

void Ragdoll::Update(float seconds) {
	if (std::isfinite(seconds) && seconds > 0.f) {
		elapsed += seconds;
		if (simulation)
			return simulation->Step(seconds, ground);
		pending = std::min(pending + seconds, 0.1f);
	}
}

bool Ragdoll::QueueRigidStep(float seconds, std::vector<RagdollSimulation::StepEntry>& entries) {
	if (!simulation)
		return false;
	elapsed += seconds;
	entries.push_back({simulation.get(), &ground});
	return true;
}

bool Ragdoll::Simulate(const Matrix *matrices, const uint32_t *parents, uint32_t count, const RagdollVector *pivots) {
	if (variant.bodies.empty())
		return false;
	const auto poses = [](const Matrix *from, uint32_t number) {
		std::vector<RagdollSimulation::Pose> out(number);
		for (uint32_t i = 0; i < number; i++) {
			const auto& m = from[i].m;
			out[i] = {{m[3][0], m[3][1], m[3][2]}, RagdollQuaternionFromRows({m[0][0], m[0][1], m[0][2], m[1][0], m[1][1], m[1][2], m[2][0], m[2][1], m[2][2]})};
		}
		return out;
	};
	const auto now = poses(matrices, count);
	std::vector<RagdollVector> built(count);
	std::vector<Bone> made(count);
	for (uint32_t i = 0; i < count; i++) {
		const int32_t parent = parents[i] == uint32_t(-1) ? -1 : int32_t(parents[i]);
		for (float value : now[i].position)
			if (!std::isfinite(value)) return false;
		if (parent >= int32_t(i)) return false;
		made[i].parent = parent;
		for (uint32_t k = 0; k < 3; k++)
			built[i][k] = pivots ? pivots[i][k] + (parent < 0 ? 0.f : built[parent][k]) : now[i].position[k];
		if (parent < 0) continue;
		const auto& q = now[parent].rotation;
		const std::array<float,4> back {-q[0], -q[1], -q[2], q[3]};
		made[i].rotation = RagdollMultiply(back, now[i].rotation);
		made[i].offset = RotateRagdollVector(back, {now[i].position[0] - now[parent].position[0],
			now[i].position[1] - now[parent].position[1], now[i].position[2] - now[parent].position[2]});
	}
	const auto last = initialAnimatedHistory.Previous();
	const bool moved = initialAnimatedHistory.HasPrevious() && last.size() == count;
	simulation = RagdollSimulation::Make(variant, built, now, moved ? poses(last.data(), count) : std::vector<RagdollSimulation::Pose>(),
		initialAnimatedHistory.IntervalSeconds(), RagdollSimulation::SelfContacts::Normal);
	if (!simulation)
		return false;
	for (uint32_t i = 0; i < simulation->NumBodies(); i++) {
		Bone& bone = made[simulation->GetBone(i)];
		bone.body = int32_t(i);
		// Bodies hang together like the model as it was built, and animations may have moved bones off it
		if (i && bone.parent >= 0 && pivots)
			bone.offset = pivots[simulation->GetBone(i)];
	}
	bones = std::move(made);
	if (!ground)
		ground = [z = floorZ](VectorArg min, VectorArg max, CollisionBodyGeometry& out) {
			const Vector a {min.x, min.y, z, 0.f}, b {max.x, min.y, z, 0.f}, c {max.x, max.y, z, 0.f}, d {min.x, max.y, z, 0.f};
			out.triangles.push_back({{{a, b, c}}, 0, CollisionHit::noSegment});
			out.triangles.push_back({{{a, c, d}}, 0, CollisionHit::noSegment});
		};
	return true;
}

void Ragdoll::WriteBones(Matrix *matrices) const { // 0x4733F0, 0x4730A0
	const uint32_t count = uint32_t(bones.size());
	std::vector<RagdollSimulation::Pose> world(count);
	const auto hang = [&](uint32_t i, const RagdollSimulation::Pose& parent) {
		const RagdollVector offset = RotateRagdollVector(parent.rotation, bones[i].offset);
		world[i].position = {parent.position[0] + offset[0], parent.position[1] + offset[1], parent.position[2] + offset[2]};
		world[i].rotation = RagdollMultiply(parent.rotation, bones[i].rotation);
	};
	// What the first body hangs on comes along with it, so that nothing else stays behind
	const uint32_t first = simulation->GetBone(0);
	std::vector<bool> done(count);
	world[first] = {simulation->GetBonePosition(0), simulation->GetBody(0).orientation};
	done[first] = true;
	for (int32_t child = int32_t(first), i = bones[first].parent; i >= 0; child = i, i = bones[i].parent) {
		const auto& q = bones[child].rotation;
		world[i].rotation = RagdollMultiply(world[child].rotation, {-q[0], -q[1], -q[2], q[3]});
		const RagdollVector offset = RotateRagdollVector(world[i].rotation, bones[child].offset);
		for (uint32_t k = 0; k < 3; k++)
			world[i].position[k] = world[child].position[k] - offset[k];
		done[i] = true;
	}
	for (uint32_t i = 0; i < count; i++) {
		if (!done[i] && bones[i].parent < 0)
			continue; // hangs on nothing
		if (!done[i]) {
			hang(i, world[bones[i].parent]);
			if (bones[i].body >= 0) {
				world[i].rotation = simulation->GetBody(uint32_t(bones[i].body)).orientation;
				if (simulation->PlacesBone(uint32_t(bones[i].body)))
					world[i].position = simulation->GetBonePosition(uint32_t(bones[i].body));
			}
		}
		for (uint32_t row = 0; row < 3; row++) {
			const RagdollVector axis = RotateRagdollVector(world[i].rotation, {row == 0 ? 1.f : 0.f, row == 1 ? 1.f : 0.f, row == 2 ? 1.f : 0.f});
			for (uint32_t k = 0; k < 3; k++)
				matrices[i].m[row][k] = axis[k];
		}
		for (uint32_t k = 0; k < 3; k++)
			matrices[i].m[3][k] = world[i].position[k];
	}
}

void Ragdoll::Apply(Matrix *matrices, const uint32_t *parents, uint32_t count, VectorArg feet, const RagdollVector *pivots) {
	if (!matrices || !count || count > maxJoints || !finite(feet) || (NeedsParents() && !parents)) return;
	if (low) return;
	if (!simulation && joints.empty()) {
		floorZ = feet.z;
		if (Simulate(matrices, parents, count, pivots)) // the push is not from retail
			for (uint32_t i = 0; i < simulation->NumBodies(); i++) {
				const float push = std::max(0.f, simulation->GetBody(i).position[2] - floorZ) * .012f;
				simulation->Push(i, {directionX * push, directionY * push, 0.f});
			}
	}
	if (simulation) {
		if (bones.size() == count)
			WriteBones(matrices);
		return;
	}
	if (joints.empty()) {
		const auto& rigBodies = variant.bodies;
		float highest = -INFINITY;
		for (uint32_t i=0; i<count; ++i) {
			const Vector p = point(matrices[i]);
			if (!finite(p) || (parents[i] != uint32_t(-1) && parents[i] >= i)) return;
			highest = std::max(highest,p.z);
		}
		low = highest - feet.z < 253.f;
		floorZ = feet.z;
		if (low) return;
		bool mapped = !rigBodies.empty();
		for (uint32_t i=0; mapped && i<rigBodies.size(); ++i)
			mapped = rigBodies[i].bone < count && rigBodies[i].startBone < count &&
			         rigBodies[i].endBone < count && rigBodies[i].parent < int32_t(i) && rigBodies[i].parent >= -1;
		authored = mapped;
		const uint32_t total = mapped ? uint32_t(rigBodies.size()) : count;
		joints.reserve(total);
		owners.assign(count,-1);
		for (uint32_t i=0; i<total; ++i) {
			const uint32_t bone = mapped ? rigBodies[i].bone : i;
			const RagdollBody *body = mapped ? &rigBodies[i] : nullptr;
			const Vector p = body ? (offsetPoint(matrices[body->startBone], matrices[0], body->startOffset) +
			                          offsetPoint(matrices[body->endBone], matrices[0], body->endOffset)) * 0.5f : point(matrices[bone]);
			if (!finite(p)) { joints.clear(); owners.clear(); return; }
			const int32_t parent = mapped ? rigBodies[i].parent : parents[i] == uint32_t(-1) ? -1 : int32_t(parents[i]);
			const float height = std::max(0.f,p.z-floorZ);
			const Vector push {directionX*height*0.003f, directionY*height*0.003f, 0.f, 0.f};
			const float inverseMass = body && body->mass > 0.001f ? 1.f / body->mass : 1.f;
			const float contactRadius = body && body->radius > 0.f ?
				std::clamp(std::max(body->radius, body->box ? body->secondRadius : 0.f) * radiusScale, 1.f, 316.f) : radius;
			joints.push_back({p,p+-push,p,parent,parent < 0 ? 0.f : length(p+-joints[parent].rest),bone,
			                  inverseMass,contactRadius});
			owners[bone] = int32_t(i);
		}
		for (uint32_t i=0; i<count; ++i)
			if (owners[i] < 0 && parents[i] != uint32_t(-1)) owners[i] = owners[parents[i]];
	}
	if (owners.size() != count) return;
	// Verlet integration with fixed steps and distance constraints. Both loops have fixed bounds.
	while (pending >= step) {
		for (Joint& j : joints) {
			const Vector velocity = (j.position+-j.previous)*0.985f;
			j.previous = j.position;
			j.position += velocity + Vector{0,0,-gravity*step*step,0};
			j.position.z = std::max(j.position.z, floorZ+j.contactRadius);
		}
		for (int pass=0; pass<6; ++pass) {
			for (size_t i=1; i<joints.size(); ++i) {
				Joint& j = joints[i];
				if (j.parent < 0 || j.length < 0.001f) continue;
				Joint& p = joints[j.parent];
				const Vector delta = j.position+-p.position;
				const float d = length(delta);
				if (d < 0.001f) continue;
				const float sum = j.inverseMass + p.inverseMass;
				const Vector correction = delta*((d-j.length)/(d*sum));
				j.position += -correction*j.inverseMass;
				p.position += correction*p.inverseMass;
				j.position.z = std::max(j.position.z,floorZ+j.contactRadius);
				p.position.z = std::max(p.position.z,floorZ+p.contactRadius);
			}
		}
		pending -= step;
	}
	// Align each segment to its parent link. Leaves inherit the parent's turn.
	for (uint32_t i=0; i<count; ++i) {
		if (owners[i] < 0) continue;
		const Joint& j = joints[owners[i]];
		const Vector from = j.parent >= 0 ? j.rest+-joints[j.parent].rest : Vector{0,0,1,0};
		const Vector to = j.parent >= 0 ? j.position+-joints[j.parent].position : from;
		const Vector offset = point(matrices[i])+-j.rest;
		const Vector place = j.position+align(offset,from,to);
		for (int axis=0; axis<3; ++axis) {
			const Vector v {matrices[i].m[axis][0],matrices[i].m[axis][1],matrices[i].m[axis][2],0};
			const Vector r = align(v,from,to);
			matrices[i].m[axis][0]=r.x; matrices[i].m[axis][1]=r.y; matrices[i].m[axis][2]=r.z;
		}
		matrices[i].m[3][0]=place.x;
		matrices[i].m[3][1]=place.y;
		matrices[i].m[3][2]=place.z;
	}
}

void Ragdoll::WriteTrace(std::FILE *file, uint32_t instanceId, const Matrix *matrices, uint32_t count) {
	if (!file || !matrices || (!simulation && joints.empty())) return;
	static std::mutex traceLock;
	std::lock_guard<std::mutex> guard(traceLock);
	for (uint32_t i = 0; i < (simulation ? simulation->NumBodies() : joints.size()); ++i) {
		const uint32_t bone = simulation ? simulation->GetBone(i) : joints[i].bone;
		if (bone >= count) continue;
		const Matrix& m = matrices[bone];
		const RagdollVector center = simulation ? simulation->GetBody(i).position :
			RagdollVector {joints[i].position.x, joints[i].position.y, joints[i].position.z};
		std::fprintf(file, "%u,%u,%u,%llu,%.9g,%u,%u,%.9g,%.9g,%.9g",
			instanceId, authored || simulation ? 1u : 0u, variantIndex,
			static_cast<unsigned long long>(sample), elapsed, i, bone, center[0], center[1], center[2]);
		for (int row = 0; row < 4; ++row)
			for (int column = 0; column < 3; ++column)
				std::fprintf(file, ",%.9g", m.m[row][column]);
		std::fputc('\n', file);
	}
	++sample;
}

bool Ragdoll::IsSettled() const {
	if (low) return true;
	if (simulation) return simulation->IsAsleep();
	if (joints.empty()) return false;
	for (const Joint& j : joints)
		if (length(j.position+-j.previous) > 0.2f) return false;
	return true;
}
}
