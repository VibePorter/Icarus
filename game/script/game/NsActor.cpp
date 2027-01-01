#include <cstdio>
#include <cstring>
#include "cdcNative/game/NsInstance.h"
#include "cdcResource/DTPTypes.h"
#include "cdcScript/NativeInit.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcScript/Skipped.h"
#include "cdcWorld/Instance.h"
#include "game/AI/EnemyUpdate.h"
#include "game/Actor/HealthUpdate.h"
#include "game/Actor/PatrolUpdate.h"
#include "game/DX3Player.h"
#include "game/GameState.h"
#include "game/PlayerState.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"
#include "game/dtp/objecttypes/npcintro.h"
#include "NsActor.h"
#include "NsController.h"

using namespace cdc;

extern GlobalPlayerInfo *globalPlayerInfo;

static void returnBool(void *result, bool value) { *static_cast<uint8_t*>(result) = value; }

static NsInstance& scriptOf(void *self) { return *static_cast<NsInstance*>(static_cast<ScriptObject*>(self)); }

static void returnObject(void *result, GCObject *object) { GCAssign<GCObject>(*static_cast<GCObject**>(result), object); }

// Scripts override this to create what steers the actor, 0x838F30
static void noController(void*, int32_t, DataValue*, void *result) { returnObject(result, nullptr); }
static void createController(void*, int32_t, DataValue *args, void *result) { // 0x77E030
	returnObject(result, CONTROLLER_Create(args[0].stringValue));
}
static void getController(void *self, int32_t, DataValue*, void *result) { // 0x77FA10
	returnObject(result, CONTROLLER_Of(*static_cast<NsInstance*>(static_cast<ScriptObject*>(self))));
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

// 0x782350, the action Weapon_Holster, or a quick one. It says whether there was something to put away
static void putAway(void *self, int32_t, DataValue*, void *result) {
	DX3Player *player = playerOf(self);
	const bool can = player && player->weapon.drawn;
	if (can)
		player->weapon.Holster();
	returnBool(result, can);
}

static void getFallHeight(void *self, int32_t, DataValue*, void *result) { // 0x77F250. Others don't fall here
	const DX3Player *player = playerOf(self);
	const float height = player ? player->fallHeight : 0.f;
	memcpy(result, &height, 4);
}

// 0x77EC20, about the use of objects by an actor, which has no such part here. Retail says yes then
static void isFreeToUse(void*, int32_t, DataValue*, void *result) { returnBool(result, true); }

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

// Routes, from a waypointset or a waypointnode
template<PatrolSlot slot> static void setRoute(void *self, int32_t, DataValue *args, void*) {
	if (const void *value = args[0].nativeValue)
		PATROL_Assign(instanceOf(self), uint32_t(slot), {uint16_t(wordOf(value, 1)), uint16_t(wordOf(value, 1) >> 16), 0});
}
template<PatrolSlot slot> static void setRouteFrom(void *self, int32_t, DataValue *args, void*) {
	if (const void *value = args[0].nativeValue)
		PATROL_Assign(instanceOf(self), uint32_t(slot), {uint16_t(wordOf(value, 0)), uint16_t(wordOf(value, 1)), int32_t(wordOf(value, 2))});
}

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

static void hasLowHealth(void *self, int32_t, DataValue*, void *result) { // 0x77E8D0
	const HealthSystem *health = HEALTH_Of(instanceOf(self));
	returnBool(result, health && health->IsLow());
}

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
	NsInstance::s_actorType = type.type;
	type.InitFunction(0, noController);
	type.InitFunction(8, createController);
	type.InitFunction(9, getController);
	type.InitFunction(25, skipped<"an action of an actor">);
	type.InitFunction(26, perform);
	type.InitFunction(24, skipped<"function 24 of an actor">); // virtual function 1D, a bool
	type.InitFunction(28, putAway);
	type.InitFunction(63, hasPickup);
	type.InitFunction(64, addPickup);
	type.InitFunction(65, removePickup);
	type.InitFunction(66, skipped<"a setting of an NPC">); // 0x830740, of its AI
	type.InitFunction(68, giveItem);
	type.InitFunction(70, [](void*, int32_t, DataValue*, void*) {}); // 0x77F000 ends the use of an object, see isFreeToUse
	type.InitFunction(78, [](void *self, int32_t, DataValue*, void *result) { returnBool(result, scriptOf(self).m_flag10C); });
	type.InitFunction(79, [](void *self, int32_t, DataValue *args, void*) { scriptOf(self).m_flag10C = args[0].int8Value != 0; }); // 0x77F680
	type.InitFunction(92, isInActionState);
	type.InitFunction(93, isInAction);
	type.InitFunction(101, hasLowHealth);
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
	type.InitFunction(137, getFallHeight);
	type.InitFunction(139, skipped<"a stance that a script gives to an actor">); // 0x77F1A0
	type.InitFunction(146, isFreeToUse);
}

// "AI/Ignore Player", a setting of the debug menu of retail, which is off by default. 0x7882C0
static void isIgnoredByAi(void*, int32_t, DataValue*, void *result) { returnBool(result, false); }

static void moveTo(void*, int32_t, DataValue *args, void*) { // 0x789260
	if (args[0].nativeValue)
		GAME_MovePlayer(wordOf(args[0].nativeValue, 0));
}

template<bool locked> static void lock(void*, int32_t, DataValue*, void*) { GAME_LockPlayer(locked); }

static void returnFloat(void *result, float value) { memcpy(result, &value, 4); }

// What ask(energy, values) says. Nothing without a player
template<auto ask> static void getEnergy(void *self, int32_t, DataValue*, void *result) {
	const DX3Player *player = playerOf(self);
	returnFloat(result, player ? float(ask(player->energy, PLAYER_GetEnergyValues())) : 0.f);
}
template<auto ask> static void getCells(void *self, int32_t, DataValue*, void *result) {
	const DX3Player *player = playerOf(self);
	const int32_t count = player ? int32_t(ask(player->energy, PLAYER_GetEnergyValues())) : 0;
	memcpy(result, &count, 4);
}
static void isCellLow(void *self, int32_t, DataValue*, void *result) {
	const DX3Player *player = playerOf(self);
	returnBool(result, player && player->energy.IsCellLow(PLAYER_GetEnergyValues()));
}
static void useEnergy(void *self, int32_t, DataValue *args, void *result) { // TODO: the message if there is too little
	DX3Player *player = playerOf(self);
	returnBool(result, player && player->energy.Use(args[0].floatValue));
}
static void emptyEnergy(void *self, int32_t, DataValue*, void*) {
	if (DX3Player *player = playerOf(self))
		player->energy.Empty();
}
static void addEnergy(void *self, int32_t, DataValue *args, void*) {
	if (DX3Player *player = playerOf(self))
		player->energy.Add(args[0].floatValue, PLAYER_GetEnergyValues());
}
static void fillEnergy(void *self, int32_t, DataValue*, void*) {
	if (DX3Player *player = playerOf(self))
		player->energy.Fill(PLAYER_GetEnergyValues());
}

template<auto heal> static void healPlayer(void *self, int32_t, DataValue *args, void*) {
	if (DX3Player *player = playerOf(self))
		(player->health.*heal)(args[0].floatValue);
}

// The bool of the first two is about an augmentation that is on at the moment. There is none here
static void failAugmentations(void *self, int32_t, DataValue*, void*) {
	if (playerOf(self))
		PLAYER_FailAugmentations(-1.f);
}
static void failAugmentationsFor(void *self, int32_t, DataValue *args, void*) {
	if (playerOf(self) && args[0].floatValue >= 0.f)
		PLAYER_FailAugmentations(args[0].floatValue);
}
static void restoreAugmentations(void *self, int32_t, DataValue*, void*) {
	if (playerOf(self))
		PLAYER_RestoreAugmentations();
}
static void haveAugmentationsFailed(void *self, int32_t, DataValue*, void *result) {
	const DX3Player *player = playerOf(self);
	returnBool(result, player && player->failure.active);
}
static void startEffect(void *self, int32_t, DataValue *args, void*) {
	if (playerOf(self))
		PLAYER_StartEffect(uint32_t(args[0].int32Value));
}

static void stopUpdates(void *self, int32_t, DataValue *args, void*) { // TODO: message 49 when it begins
	if (DX3Player *player = playerOf(self))
		player->stopsUpdates = args[0].int8Value != 0;
}

static void setInputMap(void*, int32_t, DataValue *args, void*) {
	if (!args[0].nativeValue)
		return;
	PlayerControls controls = GAME_GetControls();
	controls.inputMap = wordOf(args[0].nativeValue, 1);
	GAME_SetControls(controls);
}
static void setFalling(void*, int32_t, DataValue *args, void*) {
	PlayerControls controls = GAME_GetControls();
	controls.fallInputMap = !args[0].int8Value || !globalPlayerInfo ? 0 : controls.pacific ? globalPlayerInfo->pacificFallInputMap : globalPlayerInfo->fallInputMap;
	GAME_SetControls(controls);
}

// Augmentations that are switched on: any, and the upgrades 0x35 to 0x37. Those here are never. 0x787760
static void usesAugmentation(void*, int32_t, DataValue*, void *result) { returnBool(result, false); }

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
	using Energy = EnergySystem;
	using Values = EnergyValues;
	type.InitFunction(4, getEnergy<[](const Energy& energy, const Values&) { return energy.Get(); }>); // 0x6A23F0
	type.InitFunction(5, getCells<[](const Energy& energy, const Values& values) { return energy.FullCells(values); }>);
	type.InitFunction(6, getEnergy<[](const Energy& energy, const Values& values) { return energy.InCell(values); }>);
	type.InitFunction(7, isCellLow);
	type.InitFunction(8, getEnergy<[](const Energy&, const Values& values) { return values.Maximum(); }>);
	type.InitFunction(9, getEnergy<[](const Energy&, const Values& values) { return values.delay; }>); // 0x65E6A0
	type.InitFunction(10, getEnergy<[](const Energy&, const Values& values) { return values.pointsPerCell; }>); // 0x65E6D0
	type.InitFunction(11, getCells<[](const Energy&, const Values& values) { return values.cells; }>); // 0x65E6F0
	type.InitFunction(12, getEnergy<[](const Energy&, const Values& values) { return values.rate; }>); // 0x65E710
	type.InitFunction(13, useEnergy);
	type.InitFunction(14, emptyEnergy);
	type.InitFunction(15, addEnergy);
	type.InitFunction(16, fillEnergy);
	type.InitFunction(17, healPlayer<&HealthSystem::HealBase>);
	type.InitFunction(18, healPlayer<&HealthSystem::Heal>); // 0x6676C0
	type.InitFunction(22, failAugmentations);
	type.InitFunction(23, failAugmentationsFor);
	type.InitFunction(24, restoreAugmentations);
	type.InitFunction(25, haveAugmentationsFailed); // 0x5EE8B0
	type.InitFunction(26, startEffect);
	type.InitFunction(30, usesAugmentation);
	type.InitFunction(31, usesAugmentation);
	type.InitFunction(32, usesAugmentation);
	type.InitFunction(33, usesAugmentation); // upgrade 0x37, 0x787810
	type.InitFunction(34, skipped<"function 34 of the player">); // 0x787A80
	type.InitFunction(35, skipped<"the removal of some pickups of the player">); // 0x787AA0
	type.InitFunction(37, lock<false>);
	type.InitFunction(38, lock<true>);
	type.InitFunction(39, lock<true>); // 0x7875D0. Only pausing and commentary still work, and 37 ends it
	type.InitFunction(40, stopUpdates); // 0x787610
	type.InitFunction(42, isIgnoredByAi);
	type.InitFunction(43, setEndlessAmmunition);
	type.InitFunction(45, skipped<"function 45 of the player">); // 0x787BA0
	type.InitFunction(46, skipped<"ending some actions of the player">); // 0x787BB0
	type.InitFunction(48, isReady);
	type.InitFunction(49, setInputMap); // 0x787D60
	type.InitFunction(50, skipped<"an input map for aiming">); // 0x787DA0. TODO: once there is ironsight
	type.InitFunction(51, setFalling); // 0x7882D0
	type.InitFunction(60, putWeaponAway);
}

// Only what the level gave them. Nobody can take it from them yet. 0x785B70
static void hasItems(void *self, int32_t, DataValue*, void *result) {
	const Instance *instance = instanceOf(self);
	const auto *intro = instance && instance->objectFamilyId == 0x53 ? static_cast<const dtp::IntroDataNpc*>(instance->introData) : nullptr;
	returnBool(result, intro && intro->type == dtp::IntroDataNpc::kType && intro->numItems);
}

// Whether somebody has searched them, D of their items. Nobody can. 0x785B60
static void isSearched(void*, int32_t, DataValue*, void *result) { returnBool(result, false); } // TODO

static void getAiState(void *self, int32_t, DataValue*, void *result) { // 0x785720
	const Instance *instance = instanceOf(self);
	const uint32_t state = instance ? uint32_t(ENEMY_State(instance->introUniqueID)) : 0;
	memcpy(result, &state, 4);
}

static void noticeSomebody(void *self, int32_t, DataValue *args, void*) { // 0x785A20. Only the player is looked for here
	const Instance *instance = instanceOf(self);
	uint32_t other;
	if (!instance || !args[0].nativeValue)
		return;
	memcpy(&other, args[0].nativeValue, 4);
	const DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	if (player && player->instance && player->instance == Instance::Find(other))
		ENEMY_Notice(instance->introUniqueID);
}

void InitActorNpcMethods(NativeScriptType& type) { // TODO: the others, which are mostly up to the AI
	type.InitFunction(4, setRoute<PatrolSlot::Calm>); // 0x786C40
	type.InitFunction(5, setRoute<PatrolSlot::CalmedDown>);
	type.InitFunction(6, setRoute<PatrolSlot::Alarmed>);
	type.InitFunction(7, setRoute<PatrolSlot::AlarmedOther>);
	type.InitFunction(8, setRouteFrom<PatrolSlot::Calm>); // 0x786D40
	type.InitFunction(9, setRouteFrom<PatrolSlot::CalmedDown>);
	type.InitFunction(10, setRouteFrom<PatrolSlot::Alarmed>);
	type.InitFunction(11, setRouteFrom<PatrolSlot::AlarmedOther>);
	type.InitFunction(12, getAiState);
	type.InitFunction(14, skipped<"another faction of an NPC">); // 0x785850
	type.InitFunction(21, skipped<"an interaction of an NPC">);
	type.InitFunction(27, noticeSomebody);
	type.InitFunction(30, skipped<"a setting of an NPC">); // 0x785790, a bool for its AI. Barks are function 30 of controllers
	type.InitFunction(31, isSearched);
	type.InitFunction(32, hasItems);
	type.InitFunction(39, skipped<"function 39 of an NPC">); // 0x831F00
}
