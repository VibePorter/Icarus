#include <algorithm>
#include <cmath>
#include "CollisionWorld.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceDrawable.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"

using namespace cdc;

namespace {

struct Placed {
	CollideShape shape;
	uint32_t instance;
	bool blocks[3]; // by purpose
};

std::vector<Placed> placed;
bool upToDate = false;

// The place of a shape on a segment, or false if the segment is squashed or was never set
bool place(const Matrix& segment, const float *position, const float *rotation, CollideShape& out, float (&scale)[3]) {
	const float x = rotation[0], y = rotation[1], z = rotation[2], w = rotation[3];
	const float local[3][3] = {
		{1 - 2*(y*y + z*z), 2*(x*y + w*z), 2*(x*z - w*y)},
		{2*(x*y - w*z), 1 - 2*(x*x + z*z), 2*(y*z + w*x)},
		{2*(x*z + w*y), 2*(y*z - w*x), 1 - 2*(x*x + y*y)}};
	auto turn = [&](const float *v, uint32_t i) { return v[0]*segment.m[0][i] + v[1]*segment.m[1][i] + v[2]*segment.m[2][i]; };
	for (uint32_t i = 0; i < 3; i++) {
		out.center.vec128[i] = turn(position, i) + segment.m[3][i];
		for (uint32_t j = 0; j < 3; j++)
			out.axes[j].vec128[i] = turn(local[j], i);
	}
	out.center.w = 0.f;
	for (uint32_t j = 0; j < 3; j++) {
		Vector& axis = out.axes[j];
		scale[j] = std::sqrt(axis.x*axis.x + axis.y*axis.y + axis.z*axis.z);
		if (!(scale[j] > 1e-6f) || !std::isfinite(scale[j]) || !std::isfinite(out.center.vec128[j]))
			return false;
		axis = {axis.x / scale[j], axis.y / scale[j], axis.z / scale[j], 0.f};
	}
	return true;
}

void placeInstance(Instance *instance) { // see 0x4C9A40 and 0x4C99A0
	if (!instance->object || !instance->object->dtpData || !instance->GetNumModels())
		return;
	const Matrix *matrices = instance->GetTransformComponent().m_matrix;
	const auto *drawable = static_cast<const InstanceDrawable*>(instance->instanceDrawable);
	const uint32_t flags = instance->object->dtpData->dword0;
	const bool stops = flags & 8, hides = flags & 0x40; // 0x4C6FD0
	if (!matrices || !drawable || drawable->QueryNoDraw() || (!stops && !hides))
		return;
	const dtp::Model *model = instance->GetMeshComponent().GetBaseModel();
	if (!model || !model->oldSegmentList)
		return;

	auto add = [&](const HShape& kind, bool beam, const CollideShape& shape) {
		if (kind.rank == 0)
			placed.push_back({shape, uint32_t(instance->introUniqueID), {hides, hides && !beam, stops}});
	};
	constexpr float straight[] = {0, 0, 0, 1};
	CollideShape shape {};
	float scale[3];
	const uint32_t numSegments = std::min<uint32_t>(model->oldNumSegments, const_cast<dtp::Model*>(model)->GetNumSegments());
	for (uint32_t i = 0; i < numSegments; i++) {
		const Segment& segment = model->oldSegmentList[i];
		if (!segment.hInfo || (segment.flags & 8)) // 0x48E3C0
			continue;
		const HInfo& info = *segment.hInfo;
		for (uint32_t j = 0; info.boxes && j < info.numBoxes; j++) {
			const HBox& box = info.boxes[j];
			if (!place(matrices[i], box.position, box.rotation, shape, scale))
				continue;
			shape.radius = 0.f;
			for (uint32_t k = 0; k < 3; k++)
				shape.half[k] = box.size[k] * 0.5f * scale[k];
			add(box.shape, box.byte42, shape);
		}
		shape.half[0] = shape.half[1] = 0.f;
		for (uint32_t j = 0; info.capsules && j < info.numCapsules; j++) {
			const HCapsule& capsule = info.capsules[j];
			if (!capsule.radius || !place(matrices[i], capsule.position, capsule.rotation, shape, scale))
				continue;
			shape.radius = capsule.radius * std::max(scale[0], scale[1]);
			shape.half[2] = capsule.length * 0.5f * scale[2];
			add(capsule.shape, capsule.byte36, shape);
		}
		for (uint32_t j = 0; info.spheres && j < info.numSpheres; j++) {
			const HSphere& sphere = info.spheres[j];
			const float position[] = {float(sphere.position[0]), float(sphere.position[1]), float(sphere.position[2])};
			if (!sphere.radius || !place(matrices[i], position, straight, shape, scale))
				continue;
			shape.radius = sphere.radius * std::max({scale[0], scale[1], scale[2]});
			shape.half[2] = 0.f;
			add(sphere.shape, sphere.byte20, shape);
		}
	}
}

const std::vector<Placed>& shapes() {
	if (!upToDate) {
		placed.clear();
		for (Instance *instance : InstanceManager::s_instances)
			placeInstance(instance);
		upToDate = true;
	}
	return placed;
}

template<class Visit>
void forEachMesh(Visit visit) {
	for (StreamUnit& unit : StreamTracker) {
		const Terrain *terrain = unit.used && unit.level ? unit.level->terrain : nullptr;
		const float *origin = terrain ? unit.level->origin : nullptr;
		if (terrain && terrain->meshInstances)
			for (uint32_t i = 0; i < terrain->numMeshInstances; i++)
				visit(terrain->meshInstances[i], Vector {origin[0], origin[1], origin[2], 0.f});
	}
}

// What stops bodies close to a box
std::vector<CollideTriangle> triangles;
std::vector<CollideShape> capsules;

void gather(VectorArg min, VectorArg max) {
	triangles.clear();
	capsules.clear();
	forEachMesh([&](const CollisionMeshInstance& mesh, VectorArg origin) { CollideGather(mesh, origin, min, max, CollisionFace::BLOCKS, triangles); });
	for (const Placed& p : shapes()) {
		if (!p.blocks[CollisionQuery::MOVEMENT] || !CollideNear(p.shape, min, max))
			continue;
		if (p.shape.radius > 0.f)
			capsules.push_back(p.shape);
		else
			CollideAddBox(p.shape, triangles);
	}
}

}

void COLLISION_InstancesMoved() { upToDate = false; }

bool COLLISION_Line(VectorArg from, VectorArg to, const CollisionQuery& query, CollisionHit& hit) {
	bool found = false;
	forEachMesh([&](const CollisionMeshInstance& mesh, VectorArg origin) {
		if (CollideLine(mesh, origin, from, to, CollisionFace::BLOCKS, hit)) {
			hit.instance = 0;
			found = true;
		}
	});
	const uint32_t *end = query.ignored + query.numIgnored;
	for (const Placed& p : shapes())
		if (p.blocks[query.purpose] && std::find(query.ignored, end, p.instance) == end && CollideLine(p.shape, from, to, hit)) {
			hit.instance = p.instance;
			found = true;
		}
	return found;
}

Vector COLLISION_Move(const CollideBody& body, VectorArg from, VectorArg delta) {
	Vector min, max;
	for (uint32_t i = 0; i < 3; i++) {
		const float reach = std::clamp(delta.vec128[i], -body.radius * collideMaxDistance, body.radius * collideMaxDistance);
		// Sliding never gets further than this, and being pushed out of a door takes a bit more
		min.vec128[i] = from.vec128[i] + std::min(reach, 0.f) - body.radius * 3.f;
		max.vec128[i] = from.vec128[i] + std::max(reach, 0.f) + body.radius * 3.f;
	}
	max.z += body.height;

	gather(min, max);
	return CollideMove(body, from, delta, triangles, capsules);
}

bool COLLISION_Floor(VectorArg from, float depth, CollideHit& hit) {
	const Vector to {from.x, from.y, from.z - depth, 0.f};
	gather(to, from);
	bool found = false;
	for (const CollideTriangle& triangle : triangles)
		found |= CollideLine(triangle, from, to, hit);
	for (const CollideShape& shape : capsules)
		found |= CollideLine(shape, from, to, hit);
	return found;
}

bool COLLISION_Fits(const CollideBody& body, VectorArg at) {
	const float r = body.radius;
	gather({at.x - r, at.y - r, at.z, 0.f}, {at.x + r, at.y + r, at.z + body.height, 0.f});
	return CollideFits(body, at, triangles, capsules);
}
