#include <cstring>
#include <memory>
#include <new>
#include "GameValues.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimTransition.h"
#include "cdcScript/NativeInit.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcObjects/UberObject.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceProcess.h"
#include "NtActorSensor.h"
#include "NtClock.h"
#include "NtTutorial.h"
#include "NtCinematic.h"
#include "NtMusic.h"
#include "NtSmartScript.h"
#include "NtSound.h"
#include "NtSticky.h"

using namespace cdc;

static Instance *instanceOf(void *self) {
	return static_cast<NsInstance*>(static_cast<ScriptObject*>(self))->m_instance;
}

static uint32_t currentModel(Instance *instance) { return instance->GetMeshComponent().m_currentBaseModel; }

// anchor

static void returnVector(void *result, Vector3 vector) {
	for (uint32_t i = 0; i < 4; i++)
		memcpy(static_cast<uint8_t*>(result) + i * 4 * slotScale, &vector.vec128[i], 4);
}

static Vector3 positionOf(const void *value) {
	const Anchor *anchor = static_cast<const AnchorValue*>(value)->anchor;
	return anchor ? anchor->GetPosition() : Vector3 {};
}

static void anchorPosition(void *value, int32_t, DataValue*, void *result) { // 0x4D5180
	returnVector(result, positionOf(value));
}

static void anchorTo(void *value, int32_t, DataValue *args, void *result) { // 0x4D7640
	const void *other = args[0].nativeValue;
	if (!other)
		return;
	const Vector3 from = positionOf(value), to = positionOf(other);
	returnVector(result, {to.x - from.x, to.y - from.y, to.z - from.z, 0.0f});
}

namespace {

class NtAnchor_ScriptType final : public NativeScriptType {
public:
	NtAnchor_ScriptType() : NativeScriptType("game/script/game/game", "anchor") { size = align = 4; }
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, anchorPosition);
		InitFunction(2, anchorTo);
		return true;
	}
	void DestroyValue(void *value) override { static_cast<AnchorValue*>(value)->Set(nullptr); }
	void CopyValue(void *value, const void *from) override {
		static_cast<AnchorValue*>(value)->Set(static_cast<const AnchorValue*>(from)->anchor);
	}
};

// Refers to a marker of a model, or describes one to add. Method 1 tells it the instance.
struct ModelMarker {
	uint32_t type = 0; // 0
	uint32_t word4 = 0;
	uint32_t number = 0; // 8, the id of a hosted marker until method 1 looks it up
	bool resolved = false; // 10
	std::shared_ptr<const NativeMarkerPlace> place; // 14, can outlive the script here
	// Retail also keeps the id of the instance, at C, and does not use it.
};
static_assert(sizeof(ModelMarker) <= 24 * slotScale && alignof(ModelMarker) <= alignof(void*));

class NtModelMarker_ScriptType final : public NativeScriptType {
	static ModelMarker& get(void *value) { return *static_cast<ModelMarker*>(value); }

	static void equal(void *value, int32_t, DataValue *args, void *result) {
		if (void *address = args[0].nativeValue) {
			const ModelMarker& a = get(value), & b = get(address);
			*static_cast<uint8_t*>(result) = a.type == b.type && a.word4 == b.word4 && a.number == b.number;
		}
	}

	static void setInstance(void *value, int32_t, DataValue *args, void*) { // 0x4DA410
		ModelMarker& marker = get(value);
		Instance *instance = args[0].object ? instanceOf(static_cast<ScriptObject*>(args[0].object)) : nullptr;
		if (marker.resolved || !instance) // retail crashes without one
			return;
		marker.resolved = true;
		const uint32_t index = currentModel(instance);
		dtp::Model *model = index < instance->GetNumModels() ? instance->GetModels()[index] : nullptr;
		if (!marker.place) {
			marker.number = InstanceMarkers::Find(model, marker.number);
			return;
		}
		marker.number = 0;
		if (!instance->GetTransformComponent().m_matrix)
			return;
		HMarker added {marker.place->segment};
		constexpr float radians = 3.14159265358979f / 180.0f;
		for (uint32_t i = 0; i < 3; i++) {
			added.position[i] = marker.place->position[i];
			added.rotation[i] = marker.place->rotation[i] * radians;
		}
		marker.number = instance->markers.Add(model, index, added);
	}

public:
	NtModelMarker_ScriptType() : NativeScriptType("game/script/game/game", "modelmarker") { size = 24; align = 4; }
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, equal);
		InitFunction(1, setInstance);
		return true;
	}
	void InitValue(void *value, const void *record) override { // 0x4DA500
		auto *marker = new (value) ModelMarker;
		auto *init = static_cast<const NativeMarkerInit*>(record);
		if (!init)
			return;
		marker->type = init->type;
		marker->word4 = init->word4;
		if (init->kind == NativeMarkerInit::HOSTED && init->data)
			memcpy(&marker->number, init->data, 4);
		if (init->kind == NativeMarkerInit::ADDED && init->data)
			marker->place = std::make_shared<NativeMarkerPlace>(*static_cast<const NativeMarkerPlace*>(init->data));
	}
	void DestroyValue(void *value) override { get(value).~ModelMarker(); }
	void CopyValue(void *value, const void *from) override { get(value) = *static_cast<const ModelMarker*>(from); }
};

}

// instance

static void instanceTriggerAnimation(void *self, int32_t, DataValue *args, void *result) { // 0x4D58D0
	*static_cast<uint8_t*>(result) = cdc::ANIM_TriggerTransition(instanceOf(self), args[0].int32Value);
}

static void setAnchor(void *self, void *result, Anchor::Kind kind, uint32_t number) {
	if (Instance *instance = instanceOf(self)) {
		const Anchor anchor {uint32_t(instance->introUniqueID), kind, number};
		static_cast<AnchorValue*>(result)->Set(&anchor);
	}
}

static void instanceAnchor(void *self, int32_t, DataValue*, void *result) { // 0x4D5370
	setAnchor(self, result, Anchor::ORIGIN, 0);
}

static void instanceSegmentAnchor(void *self, int32_t, DataValue *args, void *result) { // 0x4D53C0
	setAnchor(self, result, Anchor::SEGMENT, args[0].int32Value);
}

static void instanceMarkerAnchor(void *self, int32_t, DataValue *args, void *result) {
	setAnchor(self, result, Anchor::MARKER, args[0].int32Value);
}

static void instanceModelMarkerAnchor(void *self, int32_t, DataValue *args, void *result) { // 0x4D5410
	if (const void *marker = args[0].nativeValue)
		setAnchor(self, result, Anchor::MARKER, static_cast<const ModelMarker*>(marker)->number);
}

static void instanceReference(void *self, int32_t, DataValue*, void *result) { // 0x4D54A0, an instanceref
	if (Instance *instance = instanceOf(self))
		memcpy(result, &instance->introUniqueID, 4);
}

static void instanceSetVisible(void *self, int32_t, DataValue *args, void*) { // 0x4D5670, also for collisions
	static_cast<NsInstance*>(static_cast<ScriptObject*>(self))->visible = args[0].int8Value != 0;
	SetInstanceVisible(instanceOf(self), args[0].int8Value != 0);
}

static void instanceHide(void *self, int32_t, DataValue *args, void*) { // 0x4D5580, the same without function 16 knowing it
	SetInstanceVisible(instanceOf(self), !args[0].int8Value);
}

static void instanceIsVisible(void *self, int32_t, DataValue*, void *result) { // 0x5770F0
	*static_cast<uint8_t*>(result) = static_cast<NsInstance*>(static_cast<ScriptObject*>(self))->visible;
}

static void instanceFollowNumber(void *self, int32_t, DataValue *args, void*) { // 0x78B430
	const Instance *instance = instanceOf(self);
	if (!instance || !instance->animComponentV2 || !args[0].nativeValue)
		return;
	uint32_t variable;
	memcpy(&variable, args[0].nativeValue, 4);
	instance->animComponentV2->FollowVariable(variable, SMART_Follow(args[1].nativeValue));
}

void SetInstanceVisible(Instance *instance, bool visible) {
	auto *drawable = instance ? dynamic_cast<InstanceDrawable*>(instance->instanceDrawable) : nullptr;
	if (drawable)
		visible ? drawable->DisableNoDraw() : drawable->EnableNoDraw();
}

// Takes effect at the end of the frame. Retail ends sounds and effects of the instance here, and leaves the rest
// to the object if a flag says so. 0x4D5460
static void instanceRemove(void *self, int32_t, DataValue*, void*) {
	RemoveInstance(instanceOf(self));
}

void RemoveInstance(Instance *instance) {
	if (instance) {
		UBEROBJECT_RemoveSections(instance);
		INSTANCE_PlainDeath(instance);
	}
}

void InitInstanceMethods(NativeScriptType& type) {
	type.InitFunction(4, instanceTriggerAnimation);
	type.InitFunction(5, [](void*, int32_t, DataValue*, void*) {}); // 0x4D5740 only makes a name for debugging
	type.InitFunction(7, instanceAnchor);
	type.InitFunction(8, instanceSegmentAnchor);
	type.InitFunction(9, instanceMarkerAnchor);
	type.InitFunction(10, instanceModelMarkerAnchor);
	type.InitFunction(11, instanceRemove);
	type.InitFunction(13, instanceHide);
	type.InitFunction(15, instanceSetVisible);
	type.InitFunction(16, instanceIsVisible);
	type.InitFunction(17, instanceReference);
	type.InitFunction(55, instanceFollowNumber);
}

void RegisterGameValues(ScriptManager& manager) {
	static NtAnchor_ScriptType anchor;
	static NtModelMarker_ScriptType marker;
	manager.RegisterNativeScriptType(&anchor);
	manager.RegisterNativeScriptType(&marker);
	RegisterScriptSounds(manager);
	RegisterScriptCinematics(manager);
	RegisterScriptMusic(manager);
	RegisterActorSensors(manager);
	RegisterScriptClocks(manager);
	RegisterTutorials(manager);
	RegisterSmartScripts(manager);
	RegisterStickyValues(manager);
}
