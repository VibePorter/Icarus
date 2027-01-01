#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#include "NtActorSensor.h"
#include "GameValues.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"

// Sensors are members of scripts and tell them when actors come near their anchor or leave. Copies
// of a value share its state.
//
// Cones and beams do not sense through what is in the way. Retail looks for the bones of an actor and
// for the shapes of its body. Here an actor is an upright capsule.
//
// Missing: bodies, enemies, cloaking and restricted areas do not exist here.

using namespace cdc;

namespace {

struct ActorSensor {
	struct Sensed {
		uint32_t id;
		bool player;
	};

	uint32_t references = 1;
	const ActorSensorInit *init = nullptr; // null if there is none, and when the original value is gone
	const void *original = nullptr; // address of the value with the record
	ScriptObject *owner = nullptr; // contains the original value
	std::unique_ptr<Anchor> anchor;
	bool enabled = false;
	bool onlyTrespassers = false;
	std::vector<Sensed> sensed;
	int32_t numPlayers = 0, numOthers = 0;
	uint32_t ignored = 0; // id of an instance that does not hide actors from cones
	bool odd = false;

	static std::vector<ActorSensor*> all; // with a record
	static bool nextOdd;

	std::vector<Sensed>::iterator find(uint32_t id) {
		return std::find_if(sensed.begin(), sensed.end(), [&](const Sensed& s) { return s.id == id; });
	}

	void release() {
		if (--references == 0)
			delete this;
	}

	void detach() {
		all.erase(std::remove(all.begin(), all.end(), this), all.end());
		init = nullptr;
		original = nullptr;
		owner = nullptr;
	}

	void report(uint32_t id, bool entered);
	void set(uint32_t id, bool player, bool inside);
	void setEnabled(bool value);
	void evaluate(
		Instance *instance, bool player, const Vector3& position, const Vector3& place, const Matrix& rotation, float seconds);
	void update(Instance *player, const Vector3& playerPosition, const std::vector<uint32_t>& npcs, float seconds);
};

std::vector<ActorSensor*> ActorSensor::all;
bool ActorSensor::nextOdd = false;

// The place of an actor, from the feet up. Not from retail
constexpr float unitsPerMeter = 316.05f;
constexpr CollideBody actorBody {0.3f * unitsPerMeter, 1.75f * unitsPerMeter};
constexpr float seenHeights[] = {1.6f * unitsPerMeter, 1.2f * unitsPerMeter, 0.5f * unitsPerMeter};

bool inCone(const Vector3& place, const float *axis, float range, float degrees, const Vector& point, bool& near) { // 0x7C99F0
	const float d[] = {point.x - place.x, point.y - place.y, point.z - place.z};
	const float square = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
	if (square > range * range)
		return false;
	const float along = axis[0] * d[0] + axis[1] * d[1] + axis[2] * d[2];
	const float cosine = square > 0.0f ? std::clamp(along / std::sqrt(square), -1.0f, 1.0f) : 1.0f;
	near = std::acos(cosine) <= degrees * 0.017453292f;
	return near;
}

// Whether the way of somebody who walks leads through a door, forwards or backwards. The door goes along
// `axis` and has its middle at `place`. Seen from above. 0x7C9DF0
// TODO: in retail those who fight count wherever they walk
bool walksThrough(const Instance& instance, const Vector3& place, const float *axis, float width, float seconds) {
	if (seconds <= 0.0f || instance.wasPlaced)
		return false;
	const Vector3 &from = instance.oldPosition, &to = instance.position;
	const float x = (to.x - from.x) / seconds, y = (to.y - from.y) / seconds, z = (to.z - from.z) / seconds;
	const float square = x * x + y * y + z * z;
	// Retail knows who was moved to another place. Not all who do that here say so, but nobody is that fast
	constexpr float tooFast = 20.0f * unitsPerMeter;
	if (square < 1.0f || square > tooFast * tooFast)
		return false;
	const float doorX = axis[0] * width, doorY = axis[1] * width;
	const float toX = to.x - (place.x - doorX * 0.5f), toY = to.y - (place.y - doorY * 0.5f);
	const float across = doorX * y - doorY * x, along = toX * y - toY * x;
	if (across == 0.0f)
		return along == 0.0f;
	const float part = along / across;
	return part >= 0.0f && part <= 1.0f;
}

bool hasScript(Instance *instance, const char *native) {
	auto *script = instance->m_scriptObject.Get();
	return script && FindNativeBase(script->GetType(), native);
}

ActorSensor& stateOf(const void *value) { return **static_cast<ActorSensor* const*>(value); }

void setState(void *value, ActorSensor *state) { *static_cast<ActorSensor**>(value) = state; }

void ActorSensor::report(uint32_t id, bool entered) { // 0x7C95E0
	Instance *instance = Instance::Find(id);
	// No actor is asked for. The script of the player can be the one of its spawn point, which is none.
	if (!init || !owner || !instance || !hasScript(instance, "instance"))
		return;
	if (init->once)
		enabled = false;
	Function *function = FindNativeFunction(owner->GetType(), "gamebase", 60, 4);
	if (!function)
		return;

	references++; // the script can drop it
	GCPtr<ScriptObject> keep(owner);
	ActorSensor *self = this;
	uint64_t reference[8 * slotScale / sizeof(uint64_t)] {};
	memcpy(reference, &id, 4);
	DataValue args[4] {};
	args[0].nativeValue = &self;
	args[1].nativeValue = reference;
	args[2].intValue = numPlayers + numOthers;
	args[3].int8Value = entered;
	keep->CallFunction(keep->GetFunction(keep->GetState(), function->prototype->vtIndex), 4, args, nullptr);
	release();
}

void ActorSensor::set(uint32_t id, bool player, bool inside) { // 0x7CA320
	const auto known = find(id);
	if (inside == (known != sensed.end()))
		return;
	if (inside)
		sensed.push_back({id, player});
	else
		sensed.erase(known);
	(player ? numPlayers : numOthers) += inside ? 1 : -1;
	if (inside ? init->reportsEntering : init->reportsLeaving)
		report(id, inside);
}

void ActorSensor::setEnabled(bool value) { // 0x7CA0F0
	enabled = value;
	if (value)
		return;
	// Like in retail the numbers stay as they are, although nobody is sensed anymore
	const auto before = std::move(sensed);
	sensed.clear();
	if (init && init->reportsLeaving)
		for (const Sensed& actor : before)
			report(actor.id, false);
}

void ActorSensor::evaluate(
	Instance *instance, bool player, const Vector3& position, const Vector3& place, const Matrix& rotation, float seconds)
{
	const uint32_t id = instance->introUniqueID;
	const float *axis = rotation.m[0];
	const float range = init->range;
	const float squaredRadius = init->radius * init->radius;
	float d[3];
	for (uint32_t i = 0; i < 3; i++)
		d[i] = position.vec128[i] - place.vec128[i];
	auto square = [&] { return d[0] * d[0] + d[1] * d[1] + d[2] * d[2]; };

	bool inside;
	if (init->shape == ActorSensorInit::SPHERE) { // 0x7CA720
		inside = square() <= range * range;
	} else if (init->shape == ActorSensorInit::CONE) { // 0x7CA7D0
		// Assumption: what carries the sensor does not block its view. The lenses of security cameras are
		// inside of a box of the camera, so that they would see nothing. How retail avoids this is not known.
		const uint32_t ignore[] = {id, anchor->introUniqueID, ignored};
		inside = false;
		bool near = false;
		for (uint32_t i = 0; i < 3 && !inside && !(near && i == 2); i++) {
			const Vector point {position.x, position.y, position.z + seenHeights[i], 0.0f};
			CollisionHit hit;
			inside = inCone(place, axis, range, init->radius, point, near) &&
				!COLLISION_Line(point, place, {CollisionQuery::SIGHT, ignore, ignored ? 3u : 2u}, hit);
		}
	} else if (init->shape == ActorSensorInit::BEAM) { // 0x7CAC90
		const Vector end {place.x + axis[0] * range, place.y + axis[1] * range, place.z + axis[2] * range, 0.0f};
		CollideShape body {};
		body.center = {position.x, position.y, position.z + actorBody.height * 0.5f, 0.0f};
		body.axes[0].x = body.axes[1].y = body.axes[2].z = 1.0f;
		body.half[2] = actorBody.height * 0.5f - actorBody.radius;
		body.radius = actorBody.radius;
		CollisionHit hit, wall;
		inside = CollideLine(body, place, end, hit);
		if (inside) {
			wall.fraction = hit.fraction;
			inside = !COLLISION_Line(place, end, {CollisionQuery::BEAM, &id, 1}, wall);
		}
	} else { // 0x7CA8E0, 0x7CAA90
		const bool half = init->shape == ActorSensorInit::HALF_CYLINDER;
		if (half || init->vertical)
			d[2] -= range * 0.5f;
		else
			for (uint32_t i = 0; i < 3; i++)
				d[i] -= axis[i] * range * 0.5f;
		const float height = half || init->vertical ? d[2] : axis[0] * d[0] + axis[1] * d[1] + axis[2] * d[2];
		inside = std::fabs(height) <= range * 0.5f && square() - height * height <= squaredRadius &&
			(!half || axis[0] * d[0] + axis[1] * d[1] >= 0.0f);
		// An NPC has to be about to go through the door, and counts until it is away
		if (inside && !player && init->doorWidth > 0.5f)
			inside = find(id) != sensed.end() || walksThrough(*instance, place, rotation.m[1], init->doorWidth, seconds);
	}
	set(id, player, inside);
}

void ActorSensor::update(Instance *player, const Vector3& playerPosition, const std::vector<uint32_t>& npcs, float seconds) { // 0x7CB7A0
	if (!enabled || !anchor || !init || !owner || owner->IsStopped())
		return;
	odd = !odd;
	if (!odd)
		return;

	const auto before = sensed;
	for (const Sensed& actor : before)
		if (init && !Instance::Find(actor.id)) // removed
			set(actor.id, actor.player, false);
	if (!init || !enabled)
		return;

	const Vector3 place = anchor->GetPosition();
	const Matrix rotation = anchor->GetRotation();
	if (init->player && player && !onlyTrespassers)
		evaluate(player, true, playerPosition, place, rotation, seconds);
	if (init && init->livingNpcs && !init->enemiesOnly) {
		for (uint32_t id : npcs) {
			if (!init || !enabled)
				break;
			if (Instance *instance = Instance::Find(id))
				evaluate(instance, false, instance->position, place, rotation, seconds);
		}
	}
}

void setEnabled(void *value, int32_t, DataValue *args, void*) { stateOf(value).setEnabled(args[0].int8Value); }

void isEnabled(void *value, int32_t, DataValue*, void *result) {
	*static_cast<uint8_t*>(result) = stateOf(value).enabled;
}

void setAnchor(void *value, int32_t, DataValue *args, void*) {
	if (auto *at = static_cast<const AnchorValue*>(args[0].nativeValue))
		stateOf(value).anchor.reset(at->anchor ? new Anchor(*at->anchor) : nullptr);
}

void setOnlyTrespassers(void *value, int32_t, DataValue *args, void*) {
	stateOf(value).onlyTrespassers = args[0].int8Value;
}

void equal(void *value, int32_t, DataValue *args, void *result) {
	if (const void *other = args[0].nativeValue)
		*static_cast<uint8_t*>(result) = &stateOf(value) == &stateOf(other);
}

void setIgnored(void *value, int32_t, DataValue *args, void*) {
	if (const void *instance = args[0].nativeValue)
		memcpy(&stateOf(value).ignored, instance, 4);
}

void ignore(void*, int32_t, DataValue*, void*) {}

void forgetOthers(void *value, int32_t, DataValue*, void*) { // 0x7CA1C0
	ActorSensor& state = stateOf(value);
	const auto before = state.sensed;
	for (const auto& actor : before)
		if (!actor.player && state.init)
			state.set(actor.id, false, false);
}

class NtActorSensor_ScriptType final : public NativeScriptType {
public:
	NtActorSensor_ScriptType() : NativeScriptType("game/script/game/game", "actorsensor") { size = align = 4; }

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, ::setEnabled);
		InitFunction(1, isEnabled);
		InitFunction(2, setAnchor);
		InitFunction(3, setOnlyTrespassers);
		InitFunction(4, equal);
		InitFunction(5, setIgnored);
		InitFunction(6, forgetOthers);
		InitFunction(7, ignore); // for bodies in doorways, there are none
		InitFunction(8, ignore); // makes rays pass some objects, which are not known here
		return true;
	}

	void InitValue(void *value, const void *record) override {
		auto *state = new ActorSensor;
		if (record) {
			state->init = static_cast<const ActorSensorInit*>(record);
			state->original = value;
			state->enabled = state->init->enabled;
			state->odd = ActorSensor::nextOdd; // half of them take turns
			ActorSensor::nextOdd = !ActorSensor::nextOdd;
			ActorSensor::all.push_back(state);
		}
		setState(value, state);
	}

	void AttachValue(void *value, ScriptObject *owner) override {
		if (stateOf(value).original == value)
			stateOf(value).owner = owner;
	}

	void DestroyValue(void *value) override {
		ActorSensor& state = stateOf(value);
		if (state.original == value)
			state.detach();
		state.release();
		setState(value, nullptr);
	}

	void CopyValue(void *value, const void *from) override {
		ActorSensor *state = &stateOf(from);
		if (state == &stateOf(value))
			return;
		state->references++;
		DestroyValue(value);
		setState(value, state);
	}
};

}

void RegisterActorSensors(ScriptManager& manager) {
	static NtActorSensor_ScriptType type;
	manager.RegisterNativeScriptType(&type);
}

void UpdateScriptSensors(Instance *player, const Vector3& position, float seconds) {
	const auto sensors = ActorSensor::all;
	for (ActorSensor *sensor : sensors)
		sensor->references++; // scripts can drop them
	const uint32_t playerId = player ? player->introUniqueID : 0;
	std::vector<uint32_t> npcs; // scripts can remove instances
	if (!sensors.empty())
		for (Instance *instance : InstanceManager::s_instances)
			if (instance != player && hasScript(instance, "actor"))
				npcs.push_back(instance->introUniqueID);
	for (ActorSensor *sensor : sensors) {
		if (player && Instance::Find(playerId) != player)
			player = nullptr;
		sensor->update(player, position, npcs, seconds);
		sensor->release();
	}
}
