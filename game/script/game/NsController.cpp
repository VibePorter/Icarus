#include <cmath>
#include <cstdio>
#include <cstring>
#include "NsController.h"
#include "Anchor.h"
#include "GameValues.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcNative/game/NsUnit.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcScript/Skipped.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstncG2.h"
#include "cdcWorld/StreamUnit.h"
#include "cdcWorld/stream.h"
#include "game/AI/EnemyUpdate.h"
#include "game/Actor/Barks.h"
#include "game/Actor/MovementUpdate.h"
#include "game/Actor/Occupations.h"
#include "game/DX3Player.h"
#include "game/GameState.h"

using namespace cdc;

void NsController::MarkChildren() {
	ScriptObject::MarkChildren();
	GCMark(actor);
}

Instance *NsController::GetInstance() const { return actor ? static_cast<NsInstance*>(actor)->m_instance : nullptr; }

namespace {

int32_t createVirtual = 0; // function 0 of globalscriptbase, which scripts override

NsController& controllerOf(void *self) { return *static_cast<NsController*>(static_cast<ScriptObject*>(self)); }
Instance *instanceOf(void *self) { return controllerOf(self).GetInstance(); }

bool isPlayer(const Instance *instance) {
	const DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	return instance && player && player->instance == instance;
}

void returnBool(void *result, bool value) { *static_cast<uint8_t*>(result) = value; }
void returnWord(void *result, uint32_t value) { memcpy(result, &value, 4); }
uint32_t wordOf(const void *value, uint32_t i) {
	uint32_t word;
	memcpy(&word, static_cast<const uint8_t*>(value) + i * 4 * slotScale, 4);
	return word;
}
float floatOf(const void *value, uint32_t i) {
	const uint32_t word = wordOf(value, i);
	float number;
	memcpy(&number, &word, 4);
	return number;
}

// controller

void enable(void *self, int32_t, DataValue *args, void*) { controllerOf(self).enabled = args[0].int8Value != 0; } // 0x7AECA0

// Actions are the movements and attacks of the controller. None can be asked for here, so none runs or can end
void requestAction(void*, int32_t, DataValue*, void *result) { // 0x7B0690
	reportSkipped<"an action of a controller">();
	returnBool(result, false);
}
void noAction(void*, int32_t, DataValue*, void *result) { returnBool(result, false); } // 0x7AF3D0
void endAction(void*, int32_t, DataValue*, void*) {} // 0x7AEEA0

void getActor(void *self, int32_t, DataValue*, void *result) { // 0x7AF310
	GCAssign<GCObject>(*static_cast<GCObject**>(result), controllerOf(self).actor);
}

// A handle to look somewhere else with, -1 for none
void lookAt(void*, int32_t, DataValue*, void *result) { // 0x7B09C0
	reportSkipped<"somebody who looks at something">();
	returnWord(result, ~0u);
}
void endLookAt(void*, int32_t, DataValue*, void*) {} // 0x7AFA30

// The input of the player is read anew in every frame, so there is nothing to forget. 0x7AEE60, 0x7B9850
void stop(void *self, int32_t, DataValue*, void*) {
	if (Instance *instance = instanceOf(self); instance && !isPlayer(instance))
		MOVEMENT_Stop(instance);
}

void place(Instance *instance, const Vector3& position, float yaw) { // 0x7AF0A0
	if (!instance || !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) || !std::isfinite(yaw))
		return;
	if (isPlayer(instance)) {
		const float feet[3] {position.x, position.y, position.z};
		return GAME_PlacePlayer(feet, yaw);
	}
	MOVEMENT_Stop(instance);
	G2Instance_Place(instance, position, Euler {0.f, 0.f, yaw});
	instance->oldPosition = instance->position; // nobody walked
}

// Retail also makes them move with what the anchor is on. Nothing happens if that is gone. 0x7B0730
void placeAtAnchor(void *self, int32_t, DataValue *args, void*) {
	const Anchor *anchor = args[0].nativeValue ? static_cast<const AnchorValue*>(args[0].nativeValue)->anchor : nullptr;
	if (!anchor || !Instance::Find(anchor->introUniqueID))
		return;
	const Matrix axes = anchor->GetRotation();
	place(instanceOf(self), anchor->GetPosition(), std::atan2(axes.m[0][1], axes.m[0][0]));
}

void placeAt(void *self, int32_t, DataValue *args, void*) {
	if (const void *at = args[0].nativeValue, *rotation = args[1].nativeValue; at && rotation)
		place(instanceOf(self), {floatOf(at, 0), floatOf(at, 1), floatOf(at, 2), 0.f}, floatOf(rotation, 2));
}

void say(void *self, int32_t, DataValue *args, void*) { // 0x7B09A0
	const void *event = args[0].nativeValue;
	if (Instance *instance = instanceOf(self); instance && event && wordOf(event, 0) != ~0u)
		BARK_Say(instance, wordOf(event, 0));
}

// playercontroller

void tilt(void*, int32_t, DataValue *args, void*) { // 0x7B9340
	if (std::isfinite(args[0].floatValue))
		GAME_TiltPlayer(args[0].floatValue * 0.0174532925f);
}
template<bool hidden> void hide(void*, int32_t, DataValue*, void*) { GAME_HidePlayer(hidden); } // 0x7B9A60, 0x7B9AA0

void setHudGroup(void*, int32_t, DataValue *args, void*) { // 0x81DE20
	if (args[0].nativeValue)
		GAME_SetHudGroup(wordOf(args[0].nativeValue, 0));
}
void getHudGroup(void*, int32_t, DataValue*, void *result) { returnWord(result, GAME_GetHudGroup()); } // 0x7B98F0
void pushHudGroup(void*, int32_t, DataValue *args, void*) { // 0x7B9910
	if (args[0].nativeValue)
		GAME_PushHudGroup(wordOf(args[0].nativeValue, 0));
}
// The argument says whether it goes away at once, which it always does here. 0x7B9940
void popHudGroup(void*, int32_t, DataValue*, void*) { GAME_PopHudGroup(); }

// aicontroller

void getState(void *self, int32_t, DataValue*, void *result) { // 0x78D980, 0xC without an AI
	const Instance *instance = instanceOf(self);
	returnWord(result, instance ? uint32_t(ENEMY_State(instance->introUniqueID)) : 0xC);
}
void endOccupation(void *self, int32_t, DataValue*, void*) { // 0x6521D0, 0x652230
	if (Instance *instance = instanceOf(self))
		OCCUPATION_End(*instance);
}
void beginOccupation(void *self, int32_t, DataValue *args, void*) { // 0x652910
	Instance *instance = instanceOf(self);
	if (instance && args[0].nativeValue)
		OCCUPATION_Begin(*instance, wordOf(args[0].nativeValue, 0), args[1].floatValue);
}
void getOccupation(void *self, int32_t, DataValue*, void *result) { // 0x78D880
	const Instance *instance = instanceOf(self);
	returnWord(result, instance ? OCCUPATION_Current(*instance) : ~0u);
}
void hasOccupation(void *self, int32_t, DataValue*, void *result) { // 0x652100
	const Instance *instance = instanceOf(self);
	returnBool(result, instance && OCCUPATION_Current(*instance) != ~0u);
}
void isOccupation(void *self, int32_t, DataValue *args, void *result) { // 0x6520D0
	const Instance *instance = instanceOf(self);
	returnBool(result, instance && args[0].nativeValue && OCCUPATION_Current(*instance) == wordOf(args[0].nativeValue, 0));
}
void notice(void *self, int32_t, DataValue *args, void*) { // 0x78D270. Only the player is looked for here
	const Instance *instance = instanceOf(self), *other = args[0].nativeValue ? Instance::Find(wordOf(args[0].nativeValue, 0)) : nullptr;
	if (instance && isPlayer(other))
		ENEMY_Notice(instance->introUniqueID);
}

void initController(NativeScriptType& type) {
	type.InitFunction(0, noAction);
	type.InitFunction(2, enable);
	type.InitFunction(3, requestAction);
	type.InitFunction(4, skipped<"an action of a controller">); // 0x7AECD0
	type.InitFunction(5, endAction);
	type.InitFunction(11, getActor);
	type.InitFunction(12, lookAt); // 0x7AF810, at a place
	type.InitFunction(13, lookAt);
	type.InitFunction(14, endLookAt);
	type.InitFunction(19, stop);
	type.InitFunction(23, skipped<"somebody who waits for a script">); // 0x7AF1A0
	type.InitFunction(27, placeAtAnchor);
	type.InitFunction(28, placeAt);
	type.InitFunction(30, say);
	type.InitFunction(31, skipped<"an interaction of a controller">); // 0x791080
}

void initPlayerController(NativeScriptType& type) {
	type.InitFunction(1, tilt);
	type.InitFunction(3, skipped<"function 3 of the controller of the player">); // 0x7B9960
	type.InitFunction(4, hide<true>);
	type.InitFunction(5, hide<false>);
	type.InitFunction(6, setHudGroup);
	type.InitFunction(7, getHudGroup);
	type.InitFunction(8, pushHudGroup);
	type.InitFunction(9, popHudGroup);
}

// TODO: the others, which are for the plans of the AI of retail. It calls the scripts that use them
void initAiController(NativeScriptType& type) {
	type.InitFunction(1, getState);
	type.InitFunction(2, endOccupation);
	type.InitFunction(3, endOccupation);
	type.InitFunction(4, endOccupation);
	type.InitFunction(5, beginOccupation);
	type.InitFunction(8, getOccupation);
	type.InitFunction(9, hasOccupation);
	type.InitFunction(12, notice);
	type.InitFunction(44, skipped<"the time of an occupation">); // 0x78D820
	type.InitFunction(45, isOccupation);
	type.InitFunction(50, skipped<"a fact for the plans of an NPC">); // 0x78DA60
}

void createNothing(void*, int32_t, DataValue*, void *result) { GCAssign<GCObject>(*static_cast<GCObject**>(result), nullptr); }

void initGlobalScript(NativeScriptType& type) {
	type.InitFunction(0, createNothing); // 0x84AB60
	if (auto& prototypes = type.type->blob->m_prototypes)
		createVirtual = prototypes[0].vtIndex;
}

template<class Object> class ObjectType final : public NativeScriptType {
	void (*const init)(NativeScriptType&);
public:
	ObjectType(const char *name, void (*init)(NativeScriptType&)) : NativeScriptType("game/script/game/game", name), init(init) {}
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		init(*this);
		return true;
	}
	ScriptObject *CreateObject(ScriptType *scriptType) override { return new Object(scriptType); }
};

// Tells the scripts of all units that are loaded about the player. Retail leaves it out while a saved game loads. 0x78ABD0
void tellUnits(void*, int32_t, DataValue*, void*) {
	DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	if (!player || !player->instance)
		return;
	const GCPtr<ScriptObject> who(player->instance->m_scriptObject.Get());
	for (StreamUnit& unit : StreamTracker) {
		const GCPtr<NsUnit> script(unit.IsLoaded() ? unit.scriptObject.Get() : nullptr); // it can unload its unit
		if (!script)
			continue;
		if (Function *function = FindNativeFunction(script.Get()->GetType(), "unit", 9, 1)) {
			DataValue argument {};
			argument.object = who.Get();
			script.Get()->CallFunction(script.Get()->GetFunction(script.Get()->GetState(), function->prototype->vtIndex), 1, &argument, nullptr);
		}
	}
}

void initGameGlobals(NativeScriptType& type) { type.InitFunction(3, tellUnits); }

// What a script function without a body of its own returns is null
GCPtr<ScriptObject> callForObject(ScriptObject& object, int32_t virtualIndex, int32_t count, DataValue *args) {
	GCObject *result = nullptr;
	object.CallFunction(object.GetFunction(object.GetState(), virtualIndex), count, args, &result);
	return result;
}

}

void RegisterControllers(ScriptManager& manager) {
	manager.RegisterNativeScriptType(new ObjectType<NsController>("controller", initController));
	manager.RegisterNativeScriptType(new ObjectType<NsController>("playercontroller", initPlayerController));
	manager.RegisterNativeScriptType(new ObjectType<NsController>("aicontroller", initAiController));
	manager.RegisterNativeScriptType(new ObjectType<NsGameObject>("globalscriptbase", initGlobalScript));
	manager.RegisterNativeScriptType(new ObjectType<NsGameObject>("gameglobalsbase", initGameGlobals));
}

ScriptObject *CONTROLLER_Create(const char *name) {
	ScriptObject *factory = name ? GAME_GetScripting() : nullptr;
	if (!factory)
		return nullptr;
	DataValue argument {};
	argument.stringValue = const_cast<char*>(name);
	return callForObject(*factory, createVirtual, 1, &argument).Get();
}

NsController *CONTROLLER_Of(NsInstance& actor) {
	if (actor.m_controller || actor.m_askedForController || !actor.m_instance)
		return static_cast<NsController*>(actor.m_controller);
	actor.m_askedForController = true; // also while it is created
	const ScriptType *type = NsInstance::s_actorType;
	if (!type || !type->blob->m_prototypes)
		return nullptr;
	const auto created = callForObject(actor, type->blob->m_prototypes[0].vtIndex, 0, nullptr);
	auto *controller = dynamic_cast<NsController*>(created.Get());
	if (!controller)
		return nullptr;
	GCAssign<GCObject>(controller->actor, &actor);
	GCAssign<ScriptObject>(actor.m_controller, controller);
	fprintf(stderr, "Controller: %x has one with script %x\n", actor.m_instance->introUniqueID, controller->GetType()->sectionId);
	controller->Start();
	return controller;
}
