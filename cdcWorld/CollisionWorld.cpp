#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>
#include "CollisionData.h"
#include "CollisionWorld.h"
#include "cdcAnim/AnimComponentV2.h"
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
	uint32_t segment;
	bool blocks[3]; // by purpose
	uint32_t firstFace, numFaces; // only of convex hulls, which have no shape
};

struct Group { // the shapes of an instance
	uint32_t instance, first, last;
	bool stops; // whether one of them stops bodies
	CollideBounds bounds;
};

std::vector<Placed> placed;
std::vector<CollideTriangle> placedFaces;
std::vector<Group> groups;
bool upToDate = false;

enum Family : uint16_t { PLAYER = 3, NPC = 0x53, CORPSE = 0x55 };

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

// What the rank of a shape means for lines and bodies: 0x4FB550 puts all but the first rank into a group
// that only lines hit, and 0x4C9A40 leaves these spheres out.
bool sphereCounts(const HSphere& sphere) { return sphere.radius > 2 && sphere.shape.rank != 2; }

void placeShapes(Instance *instance) { // see 0x4C9A40 and 0x4C99A0
	const Object& object = *instance->object;
	const uint16_t family = instance->objectFamilyId;
	const bool character = family == NPC || family == PLAYER;
	const Matrix *matrices = instance->GetTransformComponent().m_matrix;
	const uint32_t flags = object.dtpData->dword0;
	bool stops = flags & 8;
	const bool hides = flags & 0x40; // 0x4C6FD0
	if (!instance->GetNumModels() || !matrices || (!stops && !hides))
		return;
	const dtp::Model *model = instance->GetMeshComponent().GetBaseModel();
	if (!model || !model->oldSegmentList)
		return;
	if (stops) // 0x77BE50
		stops = family == NPC ? COLLISION_IsRobot(object) : family == CORPSE ? COLLISION_IsSolidCorpse(*instance) : family != PLAYER;

	uint32_t segmentIndex = 0;
	auto add = [&](const HShape& kind, bool beam, const CollideShape& shape, uint32_t firstFace = 0, uint32_t numFaces = 0) {
		placed.push_back({shape, segmentIndex, {hides, hides && !beam, stops && !kind.rank}, firstFace, numFaces});
	};
	constexpr float straight[] = {0, 0, 0, 1};
	CollideShape shape {};
	float scale[3];
	const uint32_t numSegments = std::min<uint32_t>(model->oldNumSegments, const_cast<dtp::Model*>(model)->GetNumSegments());
	for (uint32_t i = 0; i < numSegments; i++) {
		const Segment& segment = model->oldSegmentList[i];
		if (!segment.hInfo || (segment.flags & 8)) // 0x48E3C0
			continue;
		segmentIndex = i;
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
		// Lines miss the spheres of characters and most are removed (0x77C030)
		for (uint32_t j = 0; !character && info.spheres && j < info.numSpheres; j++) {
			const HSphere& sphere = info.spheres[j];
			const float position[] = {float(sphere.position[0]), float(sphere.position[1]), float(sphere.position[2])};
			if (!sphereCounts(sphere) || !place(matrices[i], position, straight, shape, scale))
				continue;
			shape.radius = sphere.radius * std::max({scale[0], scale[1], scale[2]});
			shape.half[2] = 0.f;
			add(sphere.shape, sphere.byte20, shape);
		}
		for (uint32_t j = 0; info.hulls && j < info.numHulls; j++) {
			const HHull& hull = info.hulls[j];
			const auto& faces = COLLISION_HullFaces(object, hull);
			if (faces.empty() || !place(matrices[i], hull.position, hull.rotation, shape, scale))
				continue;
			const Vector (&axes)[3] = shape.axes;
			const bool mirrored = (axes[0].y * axes[1].z - axes[0].z * axes[1].y) * axes[2].x +
				(axes[0].z * axes[1].x - axes[0].x * axes[1].z) * axes[2].y + (axes[0].x * axes[1].y - axes[0].y * axes[1].x) * axes[2].z < 0.f;
			const uint32_t first = uint32_t(placedFaces.size());
			for (CollideTriangle face : faces) {
				for (Vector& v : face.vertices) {
					const float at[] = {v.x * scale[0], v.y * scale[1], v.z * scale[2]};
					v = shape.center;
					for (uint32_t k = 0; k < 9; k++)
						v.vec128[k % 3] += axes[k / 3].vec128[k % 3] * at[k / 3];
				}
				if (mirrored) // the front stays outside
					std::swap(face.vertices[1], face.vertices[2]);
				placedFaces.push_back(face);
			}
			add(hull.shape, hull.byte66, shape, first, uint32_t(faces.size()));
		}
	}
}

// People stop others with an upright body that does not follow their pose. Retail makes it like that of the
// standing player for all of them, even for robots (0x77C030), and lines miss it. It stops nobody anymore
// once they are dead or, it seems, unconscious (0x77BE50), which they can't be here.
void placeBody(const Instance& instance) {
	const CollideBody& body = walkStanding.body;
	CollideShape shape {};
	shape.center = {instance.position.x, instance.position.y, instance.position.z + walkStanding.clearance + body.height * 0.5f, 0.f};
	if (!std::isfinite(shape.center.x + shape.center.y + shape.center.z))
		return;
	shape.axes[0].x = shape.axes[1].y = shape.axes[2].z = 1.f;
	shape.half[2] = body.height * 0.5f - body.radius;
	shape.radius = body.radius;
	placed.push_back({shape, CollisionHit::noSegment, {false, false, true}, 0, 0});
}

void placeInstance(Instance *instance) {
	const auto *drawable = static_cast<const InstanceDrawable*>(instance->instanceDrawable);
	if (!instance->object || !instance->object->dtpData || !drawable || drawable->QueryNoDraw())
		return;
	const uint32_t first = uint32_t(placed.size());
	placeShapes(instance);
	// Those who lie on the ground don't stand in the way any more
	if (instance->objectFamilyId == NPC && !(instance->animComponentV2 && instance->animComponentV2->HasFallen()))
		placeBody(*instance);
	if (placed.size() == first)
		return;
	Group group {uint32_t(instance->introUniqueID), first, uint32_t(placed.size())};
	for (uint32_t i = first; i < group.last; i++) {
		const Placed& p = placed[i];
		group.stops |= p.blocks[CollisionQuery::MOVEMENT];
		if (!p.numFaces)
			group.bounds.add(p.shape);
		for (uint32_t j = 0; j < p.numFaces; j++)
			for (const Vector& v : placedFaces[p.firstFace + j].vertices)
				group.bounds.add(v);
	}
	groups.push_back(group);
}

const std::vector<Group>& shapes() {
	if (!upToDate) {
		placed.clear();
		placedFaces.clear();
		groups.clear();
		for (Instance *instance : InstanceManager::s_instances)
			placeInstance(instance);
		upToDate = true;
	}
	return groups;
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
struct Source { uint32_t instance, segment; };
std::vector<Source> triangleSources, capsuleSources; // one owner per gathered primitive

void gather(VectorArg min, VectorArg max, bool trackOwners = false) {
	triangles.clear();
	capsules.clear();
	triangleSources.clear();
	capsuleSources.clear();
	forEachMesh([&](const CollisionMeshInstance& mesh, VectorArg origin) { CollideGather(mesh, origin, min, max, CollisionFace::BLOCKS, triangles); });
	if (trackOwners)
		triangleSources.resize(triangles.size(), {0, CollisionHit::noSegment});
	for (const Group& group : shapes()) {
		if (!group.stops || !group.bounds.touches(min, max))
			continue;
		for (uint32_t i = group.first; i < group.last; i++) {
			const Placed& p = placed[i];
			if (!p.blocks[CollisionQuery::MOVEMENT] || (!p.numFaces && !CollideNear(p.shape, min, max)))
				continue;
			if (p.numFaces)
				triangles.insert(triangles.end(), placedFaces.begin() + p.firstFace, placedFaces.begin() + p.firstFace + p.numFaces);
			else if (p.shape.radius > 0.f)
				capsules.push_back(p.shape);
			else
				CollideAddBox(p.shape, triangles);
			if (trackOwners) {
				triangleSources.resize(triangles.size(), {group.instance, p.segment});
				capsuleSources.resize(capsules.size(), {group.instance, p.segment});
			}
		}
	}
}

}

bool COLLISION_Box(const Instance& instance, CollideShape& box) {
	const auto& all = shapes();
	const auto group = std::find_if(all.begin(), all.end(), [&](const Group& g) { return g.instance == uint32_t(instance.introUniqueID); });
	const Matrix *matrices = instance.transformComponent.m_matrix;
	if (group == all.end() || !group->stops || !matrices)
		return false;
	float low[3], high[3];
	bool found = false;
	for (uint32_t i = group->first; i < group->last; i++) {
		const Placed& p = placed[i];
		if (!p.blocks[CollisionQuery::MOVEMENT] || p.segment == CollisionHit::noSegment)
			continue;
		if (!found) {
			constexpr float position[3] {}, straight[] = {0, 0, 0, 1};
			float scale[3];
			if (!place(matrices[p.segment], position, straight, box, scale))
				return false;
			std::fill_n(low, 3, std::numeric_limits<float>::max());
			std::fill_n(high, 3, -std::numeric_limits<float>::max());
			found = true;
		}
		for (uint32_t k = 0; k < 3; k++) {
			const Vector& axis = box.axes[k];
			const auto along = [&](const Vector& v) { return v.x * axis.x + v.y * axis.y + v.z * axis.z; };
			const auto add = [&](const Vector& v, float around) {
				low[k] = std::min(low[k], along(v) - along(box.center) - around);
				high[k] = std::max(high[k], along(v) - along(box.center) + around);
			};
			if (!p.numFaces) {
				float around = p.shape.radius;
				for (uint32_t j = 0; j < 3; j++)
					around += p.shape.half[j] * std::fabs(along(p.shape.axes[j]));
				add(p.shape.center, around);
			}
			for (uint32_t j = 0; j < p.numFaces; j++)
				for (const Vector& v : placedFaces[p.firstFace + j].vertices)
					add(v, 0.f);
		}
	}
	for (uint32_t k = 0; found && k < 3; k++) {
		for (uint32_t j = 0; j < 3; j++)
			box.center.vec128[j] += box.axes[k].vec128[j] * (low[k] + high[k]) * 0.5f;
		box.half[k] = (high[k] - low[k]) * 0.5f;
	}
	box.radius = 0.f;
	return found;
}

void COLLISION_BodyGeometry(VectorArg min, VectorArg max,
    const CollisionQuery& query, CollisionBodyGeometry& out) {
    out.triangles.clear();
    out.shapes.clear();
    if (query.purpose != CollisionQuery::MOVEMENT) return;
    for (size_t axis=0; axis<3; ++axis)
        if (!std::isfinite(min.vec128[axis]) || !std::isfinite(max.vec128[axis]) ||
            min.vec128[axis] > max.vec128[axis]) return;
    // gather() retains the movement-query filters and ownership of placed faces.
    gather(min,max,true);
    auto ignored = [&](uint32_t instance) {
        return instance != 0 && query.ignored &&
            std::find(query.ignored,query.ignored+query.numIgnored,instance) !=
                query.ignored+query.numIgnored;
    };
    out.triangles.reserve(triangles.size());
    out.shapes.reserve(capsules.size());
    for (size_t i=0; i<triangles.size(); ++i)
        if (!ignored(triangleSources[i].instance))
            out.triangles.push_back({triangles[i],triangleSources[i].instance,triangleSources[i].segment});
    for (size_t i=0; i<capsules.size(); ++i)
        if (!ignored(capsuleSources[i].instance))
            out.shapes.push_back({capsules[i],capsuleSources[i].instance,capsuleSources[i].segment});
}

void COLLISION_InstancesMoved() { upToDate = false; }

bool COLLISION_Line(VectorArg from, VectorArg to, const CollisionQuery& query, CollisionHit& hit) {
	bool found = false;
	auto finds = [&](uint32_t instance, uint32_t segment) {
		hit.instance = instance;
		hit.segment = segment;
		found = true;
	};
	forEachMesh([&](const CollisionMeshInstance& mesh, VectorArg origin) {
		if (CollideLine(mesh, origin, from, to, CollisionFace::BLOCKS, hit))
			finds(0, CollisionHit::noSegment);
	});
	for (const Group& group : shapes()) {
		if (!group.bounds.touches(from, to, hit.fraction) ||
			(query.ignored && std::find(query.ignored, query.ignored + query.numIgnored, group.instance) != query.ignored + query.numIgnored))
			continue;
		for (uint32_t i = group.first; i < group.last; i++) {
			const Placed& p = placed[i];
			if (!p.blocks[query.purpose])
				continue;
			if (!p.numFaces && CollideLine(p.shape, from, to, hit))
				finds(group.instance, p.segment);
			for (uint32_t j = 0; j < p.numFaces; j++)
				if (CollideLine(placedFaces[p.firstFace + j], from, to, hit))
					finds(group.instance, p.segment);
		}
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

bool COLLISION_Floor(VectorArg from, float depth, CollisionHit& hit) {
	const Vector to {from.x, from.y, from.z - depth, 0.f};
	gather(to, from, true);
	bool found = false;
	auto finds = [&](const Source& source) {
		found = true;
		hit.instance = source.instance;
		hit.segment = source.segment;
	};
	for (size_t i = 0; i < triangles.size(); i++)
		if (CollideLine(triangles[i], from, to, hit))
			finds(triangleSources[i]);
	for (size_t i = 0; i < capsules.size(); i++)
		if (CollideLine(capsules[i], from, to, hit))
			finds(capsuleSources[i]);
	return found;
}

bool COLLISION_Fits(const CollideBody& body, VectorArg at) {
	const float r = body.radius;
	gather({at.x - r, at.y - r, at.z, 0.f}, {at.x + r, at.y + r, at.z + body.height, 0.f});
	return CollideFits(body, at, triangles, capsules);
}

Vector CollisionWalkSpace::move(const CollideBody& body, VectorArg from, VectorArg delta) { return COLLISION_Move(body, from, delta); }

bool CollisionWalkSpace::floor(VectorArg from, float depth, CollideHit& hit) {
	CollisionHit found;
	static_cast<CollideHit&>(found) = hit;
	const bool result = COLLISION_Floor(from, depth, found);
	hit = found;
	return result;
}

bool CollisionWalkSpace::fits(const CollideBody& body, VectorArg at) { return COLLISION_Fits(body, at); }

namespace {

// Where the segment is, or null if the instance is gone, hidden or has another model by now
const Matrix *segmentOf(uint32_t id, uint32_t segment) {
	Instance *instance = id ? Instance::Find(id) : nullptr;
	if (!instance || !instance->object || !instance->GetNumModels())
		return nullptr;
	const auto *drawable = static_cast<const InstanceDrawable*>(instance->instanceDrawable);
	dtp::Model *model = instance->GetMeshComponent().GetBaseModel();
	const Matrix *matrices = instance->GetTransformComponent().m_matrix;
	return drawable && !drawable->QueryNoDraw() && model && matrices && segment < model->GetNumSegments() ? matrices + segment : nullptr;
}

}

void CollisionWalkSpace::stands(VectorArg feet, float depth) {
	CollisionHit hit;
	instance = 0;
	const Vector from {feet.x, feet.y, feet.z + depth * 0.5f, 0.f};
	if (!COLLISION_Floor(from, depth, hit))
		return;
	if (const Matrix *now = segmentOf(hit.instance, hit.segment)) {
		instance = hit.instance;
		segment = hit.segment;
		matrix = *now;
	}
}

Vector CollisionWalkSpace::carried(VectorArg feet, float seconds) {
	// From GlobalPlayerInfo at 0xEF4 and 0xEF8. Retail does not limit some objects (0x7816E0), which could not
	// be told apart yet.
	constexpr float fastest = 1580.278f, fastestUp = 5056.89f;
	const Matrix *now = segmentOf(std::exchange(instance, 0), segment);
	if (!now)
		return {};
	// Into the space of the segment, which can be scaled
	const auto& m = matrix.m;
	const float d[] = {feet.x - m[3][0], feet.y - m[3][1], feet.z - m[3][2]};
	float to[3] = {now->m[3][0], now->m[3][1], now->m[3][2]};
	auto minor = [&](uint32_t i, uint32_t j) {
		const uint32_t a = (i + 1) % 3, b = (i + 2) % 3, c = (j + 1) % 3, e = (j + 2) % 3;
		return m[a][c] * m[b][e] - m[a][e] * m[b][c];
	};
	const float size = m[0][0] * minor(0, 0) + m[0][1] * minor(0, 1) + m[0][2] * minor(0, 2);
	if (!(std::fabs(size) > 1e-6f))
		return {};
	for (uint32_t i = 0; i < 3; i++) {
		const float local = (d[0] * minor(i, 0) + d[1] * minor(i, 1) + d[2] * minor(i, 2)) / size;
		for (uint32_t j = 0; j < 3; j++)
			to[j] += local * now->m[i][j];
	}
	Vector way {to[0] - feet.x, to[1] - feet.y, to[2] - feet.z, 0.f};
	const float length = std::sqrt(way.x * way.x + way.y * way.y);
	if (!std::isfinite(length + way.z))
		return {};
	if (length > fastest * seconds) {
		way.x *= fastest * seconds / length;
		way.y *= fastest * seconds / length;
	}
	way.z = std::clamp(way.z, -fastestUp * seconds, fastestUp * seconds);
	return way;
}
