#include <cstdio>
#include <cstring>
#include "cdcNative/game/NsInstance.h"
#include "cdcResource/DTPTypes.h"
#include "cdcScript/NativeInit.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcScript/Skipped.h"
#include "game/Actor/HealthUpdate.h"
#include "game/DX3Player.h"
#include "game/GameState.h"
#include "NsActor.h"

using namespace cdc;

static void returnBool(void *result, bool value) { *static_cast<uint8_t*>(result) = value; }

// Its AI, or what translates the input of the player. There are no controllers here.
static void getController(void*, int32_t, DataValue*, void *result) {
	GCAssign<GCObject>(*static_cast<GCObject**>(result), nullptr);
}

// Actions are up to the controller. Retail returns false without one. 0x830B50
static void isInActionState(void*, int32_t, DataValue*, void *result) { returnBool(result, false); }

static const char *nameOf(const void *action) {
	const NativeActionInit *init = nullptr;
	if (action)
		memcpy(&init, action, sizeof(init));
	if (!init)
		return nullptr;
	const NativeAction *data = init->actionDtp;
#ifdef ICARUS_NATIVE_RESOURCES
	if (!data && init->id)
		data = getDtp<NativeAction>(init->id);
#endif
	return data ? data->name : nullptr;
}

// 0x830B70. Of the actions of the player only this one is known, which is a key and not a movement
static void isInAction(void *self, int32_t, DataValue *args, void *result) {
	DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	const Instance *instance = static_cast<NsInstance*>(static_cast<ScriptObject*>(self))->m_instance;
	const bool pressed = player && instance && player->instance == instance && player->triggersCommentary;
	const char *name = pressed ? nameOf(args[0].nativeValue) : nullptr;
	returnBool(result, name && !strcmp(name, "Trigger_Commentary"));
}


// Inventory. Only the player has one, others would need the items of their object.

static DX3Player *playerOf(void *self) { // null for anyone else
	DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	const Instance *instance = static_cast<NsInstance*>(static_cast<ScriptObject*>(self))->m_instance;
	return player && instance && player->instance == instance ? player : nullptr;
}

static PlayerPickups *pickupsOf(void *self) {
	if (DX3Player *player = playerOf(self))
		return &player->pickups;
	reportSkipped<"the inventory of an actor other than the player">();
	return nullptr;
}

// 0x830560. Performs an action, and says whether it did. Only the player draws a weapon
static void perform(void *self, int32_t, DataValue *args, void *result) {
	const char *name = nameOf(args[0].nativeValue);
	if (!name || strcmp(name, "Weapon_Draw")) {
		reportSkipped<"an action of an actor">();
		return returnBool(result, false);
	}
	DX3Player *player = playerOf(self);
	const bool can = player && player->CarriedWeapon();
	if (can)
		player->weapon.drawn = true;
	returnBool(result, can);
}

static void setEndlessAmmunition(void *self, int32_t, DataValue *args, void*) { // 0x787AF0
	if (DX3Player *player = playerOf(self))
		player->endlessAmmunition = args[0].int8Value != 0;
}

static uint32_t wordOf(const void *value, uint32_t i) {
	uint32_t word;
	memcpy(&word, static_cast<const uint8_t*>(value) + i * 4 * slotScale, 4);
	return word;
}

static Instance *instanceOf(void *self) { return static_cast<NsInstance*>(static_cast<ScriptObject*>(self))->m_instance; }

// Health. Who has none cannot be hurt, and counts as alive.

static uint32_t damageTypeOf(const DataValue& value) { return value.nativeValue ? wordOf(value.nativeValue, 0) : 0; }

static void kill(void *self, int32_t, DataValue *args, void*) { HEALTH_Kill(instanceOf(self), damageTypeOf(args[0])); } // 0x77E920
static void damage(void *self, int32_t, DataValue *args, void*) { // 0x77E940
	HEALTH_Damage(instanceOf(self), args[0].floatValue, damageTypeOf(args[1]));
}
template<bool HealthSystem::*flag> static void setFlag(void *self, int32_t, DataValue *args, void*) { // 0x77E990, 0x77E9C0
	if (HealthSystem *health = HEALTH_Of(instanceOf(self)))
		health->*flag = args[0].int8Value != 0;
}
template<bool HealthSystem::*flag> static void getFlag(void *self, int32_t, DataValue*, void *result) { // 0x77E9A0, 0x77E9E0
	const HealthSystem *health = HEALTH_Of(instanceOf(self));
	returnBool(result, !health || health->*flag);
}
static void hasDied(void *self, int32_t, DataValue*, void *result) { // 0x830DA0
	const HealthSystem *health = HEALTH_Of(instanceOf(self));
	returnBool(result, health && health->IsDead());
}
static void isAlive(void *self, int32_t, DataValue*, void *result) { // 0x830DC0
	const HealthSystem *health = HEALTH_Of(instanceOf(self));
	returnBool(result, !health || !health->IsDead());
}
static void isUnconscious(void *self, int32_t, DataValue*, void *result) {
	const HealthSystem *health = HEALTH_Of(instanceOf(self));
	returnBool(result, health && health->IsUnconscious());
}

static void getDamageType(void *self, int32_t, DataValue*, void *result) { // 0x830E70
	const HealthSystem *health = HEALTH_Of(instanceOf(self));
	const uint32_t type = health ? health->lastType : 0;
	memcpy(result, &type, 4);
}

// Set by a hit of type 0x15 that stuns, which hits do not do here. 0x77EA00
static void isStunned(void*, int32_t, DataValue*, void *result) { returnBool(result, false); }

static void getHitDirection(void*, int32_t, DataValue*, void *result) { // 0x77EB50, 0 without a hit
	reportSkipped<"the direction of the last hit">();
	const float none = 0.f;
	memcpy(result, &none, 4);
}

static void hasPickup(void *self, int32_t, DataValue *args, void *result) {
	if (!args[0].nativeValue)
		return;
	if (args[2].int8Value) { // a store of its own, 0x6D4DB0
		reportSkipped<"the question for a pickup in the second store of the player">();
		return returnBool(result, false);
	}
	const PlayerPickups *pickups = pickupsOf(self);
	returnBool(result, pickups && pickups->Count(wordOf(args[0].nativeValue, 0)) >= args[1].intValue);
}

static void addPickup(void *self, int32_t, DataValue *args, void*) { // 0x780160
	if (args[0].nativeValue)
		if (PlayerPickups *pickups = pickupsOf(self))
			pickups->Add(wordOf(args[0].nativeValue, 0), args[1].intValue);
}

static void removePickup(void *self, int32_t, DataValue *args, void*) {
	if (args[0].nativeValue)
		if (PlayerPickups *pickups = pickupsOf(self))
			pickups->Remove(wordOf(args[0].nativeValue, 0), args[1].intValue);
}

static void giveItem(void *self, int32_t, DataValue *args, void*) { // an inventoryitem, 0x784780
	if (args[0].nativeValue)
		if (PlayerPickups *pickups = pickupsOf(self))
			pickups->Add(wordOf(args[0].nativeValue, 1), int16_t(wordOf(args[0].nativeValue, 2)));
}

void InitActorMethods(NativeScriptType& type) { // TODO: the others
	type.InitFunction(8, getController); // the one with a name, 0x77E030
	type.InitFunction(9, getController);
	type.InitFunction(25, skipped<"an action of an actor">);
	type.InitFunction(26, perform);
	type.InitFunction(63, hasPickup);
	type.InitFunction(64, addPickup);
	type.InitFunction(65, removePickup);
	type.InitFunction(66, skipped<"a setting of an NPC">); // 0x830740, of its AI
	type.InitFunction(68, giveItem);
	type.InitFunction(92, isInActionState);
	type.InitFunction(93, isInAction);
	type.InitFunction(104, kill);
	type.InitFunction(105, damage);
	type.InitFunction(106, setFlag<&HealthSystem::invulnerable>);
	type.InitFunction(107, getFlag<&HealthSystem::invulnerable>);
	type.InitFunction(108, setFlag<&HealthSystem::immortal>);
	type.InitFunction(109, getFlag<&HealthSystem::immortal>);
	type.InitFunction(110, hasDied);
	type.InitFunction(111, isAlive);
	type.InitFunction(112, isStunned);
	type.InitFunction(113, isUnconscious);
	type.InitFunction(115, skipped<"the removal of an actor">);
	type.InitFunction(116, getHitDirection);
	type.InitFunction(117, getDamageType);
}

// "AI/Ignore Player", a setting of the debug menu of retail, which is off by default. 0x7882C0
static void isIgnoredByAi(void*, int32_t, DataValue*, void *result) { returnBool(result, false); }

static void moveTo(void*, int32_t, DataValue *args, void*) { // 0x789260
	if (args[0].nativeValue)
		GAME_MovePlayer(wordOf(args[0].nativeValue, 0));
}

template<bool locked> static void lock(void*, int32_t, DataValue*, void*) { GAME_LockPlayer(locked); }

// How much there is and can be. The player has no energy yet, which counts as none
static void getEnergy(void*, int32_t, DataValue*, void *result) {
	reportSkipped<"the energy of the player">();
	const float none = 0.f;
	memcpy(result, &none, 4);
}

static void putWeaponAway(void *self, int32_t, DataValue*, void*) { // 0x787E90
	if (DX3Player *player = playerOf(self))
		player->weapon.Holster();
}

// 0x787BC0. Retail also says no during some actions, which do not exist here
static void isReady(void *self, int32_t, DataValue*, void *result) {
	const HealthSystem *health = HEALTH_Of(instanceOf(self));
	returnBool(result, !health || !health->IsDead());
}

void InitActorPlayerMethods(NativeScriptType& type) { // TODO: the others
	type.InitFunction(1, moveTo);
	type.InitFunction(6, getEnergy); // 0x8321A0
	type.InitFunction(10, getEnergy); // 0x832220
	type.InitFunction(15, skipped<"energy for the player">);
	type.InitFunction(16, skipped<"a reset of the player">); // 0x8322F0
	type.InitFunction(17, skipped<"healing the player">); // 0x832310
	// 22 to 24 change a list of 65 values at +0x130 of the player. TODO: find out what they are
	type.InitFunction(22, skipped<"a change of 65 values of the player">); // 0x65C490
	type.InitFunction(23, skipped<"a change of 65 values of the player">); // 0x65C550
	type.InitFunction(24, skipped<"a change of 65 values of the player">); // 0x65BAA0
	type.InitFunction(34, skipped<"function 34 of the player">); // 0x787A80
	type.InitFunction(35, skipped<"the removal of some pickups of the player">); // 0x787AA0
	type.InitFunction(37, lock<false>);
	type.InitFunction(38, lock<true>);
	type.InitFunction(39, skipped<"function 39 of the player">); // 0x7875D0
	type.InitFunction(40, skipped<"function 40 of the player">); // 0x787610, sets a flag at +0x12F1
	type.InitFunction(42, isIgnoredByAi);
	type.InitFunction(43, setEndlessAmmunition);
	type.InitFunction(45, skipped<"function 45 of the player">); // 0x787BA0
	type.InitFunction(46, skipped<"ending some actions of the player">); // 0x787BB0
	type.InitFunction(48, isReady);
	type.InitFunction(49, skipped<"another input map for the player">); // 0x787D60
	type.InitFunction(50, skipped<"another input map for the player">); // 0x787DA0
	type.InitFunction(51, skipped<"function 51 of the player">); // 0x7882D0
	type.InitFunction(60, putWeaponAway);
}

void InitActorNpcMethods(NativeScriptType& type) { // TODO: the others, which are mostly up to the AI
	type.InitFunction(7, skipped<"waypoints for an NPC">); // 0x786D00
	type.InitFunction(8, skipped<"a waypoint for an NPC">);
	type.InitFunction(11, skipped<"a waypoint for an NPC">);
	type.InitFunction(21, skipped<"an interaction of an NPC">);
	type.InitFunction(30, skipped<"a setting of an NPC">); // 0x785790, a bool for its AI. Barks are function 30 of controllers
	type.InitFunction(39, skipped<"function 39 of an NPC">); // 0x831F00
}
