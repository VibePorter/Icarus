#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>
#include "BriefingUpdate.h"
#include "Checkpoint.h"
#include "Cinematic.h"
#include "DeferredRenderingObject.h"
#include "DX3Player.h"
#include "GameState.h"
#include "cdcObjects/ObjectScreen.h"
#include "ObjectiveManager.h"
#include "SequencerUpdate.h"
#include "cdcObjects/UberObject.h"
#include "cdcSound/SoundRooms.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceDrawable.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/InstncG2.h"
#include "cdcWorld/Scenario.h"
#include "cdcWorld/StreamUnit.h"
#include "cdcWorld/stream.h"
#include "game/Actor/HealthUpdate.h"
#include "game/Actor/MovementUpdate.h"
#include "game/Actor/PatrolUpdate.h"
#include "game/script/game/GameValues.h"
#include "game/script/game/NsTriggerVolume.h"
#include "game/script/game/NtSmartScript.h"
#include "game/script/game/NtSticky.h"
#include "game/video/VideoPlayer.h"

using namespace cdc;

namespace {

constexpr float minSeconds = 2.f; // between two of them

struct SavedInstance {
	Vector3 position;
	Euler rotation;
	bool hidden;
	std::optional<HealthSystem> health;
	std::optional<UberObjectState::Saved> uber;
	std::vector<std::vector<SectionMotion>> motions; // of its sections
	std::optional<LightState> light;
	std::vector<uint8_t> highlightable; // see UberObjectComposite
};

struct SavedLevel {
	CheckpointPlace place;
	std::vector<uint32_t> scenarios; // that are active
	std::map<uint32_t, SavedInstance> instances; // those that the level places, by id
	std::map<uint32_t, TriggerVolumeFlags> volumes;
	std::map<uint32_t, PatrolState> patrols;
	std::vector<SoundRooms::Change> soundRooms;
	int hudHides;
	std::vector<uint32_t> hudGroups;
	PlayerControls controls;
	AugmentationFailure failure;
	bool stopsUpdates;
	Sequencer::Saved graphs;
};

struct Checkpoint {
	PlayerPickups pickups;
	PlayerAugmentations augmentations;
	HealthSystem health;
	EnergySystem energy;
	Weapon weapon;
	uint32_t weaponPickup;
	bool endlessAmmunition;
	bool hasEquipment;
	ObjectiveManager::Saved objectives;
	std::function<void()> restoreSticky;
	GameVariables variables;
	std::optional<SavedLevel> level; // none if it starts over
};

std::unique_ptr<Checkpoint> checkpoint;
float sinceLast = 0.f;

DX3Player *getPlayer() { return PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr; }

struct Placed { dtp::Intro *intro; int16_t unit; };

std::map<uint32_t, Placed> placedInstances() {
	std::map<uint32_t, Placed> placed;
	for (auto& unit : StreamTracker)
		if (unit.used && unit.level && unit.level->admdData)
			for (uint32_t i = 0; i < unit.level->admdData->numObjects; i++) {
				dtp::Intro& intro = unit.level->admdData->objects[i];
				placed.insert({intro.uniqueID, {&intro, int16_t(unit.StreamUnitID)}});
			}
	return placed;
}

InstanceDrawable *drawableOf(Instance& instance) { return dynamic_cast<InstanceDrawable*>(instance.instanceDrawable); }

DeferredRenderingObject::Drawable *lightOf(Instance& instance) { return dynamic_cast<DeferredRenderingObject::Drawable*>(instance.instanceDrawable); }

std::unique_ptr<Checkpoint> save(DX3Player& player) {
	auto to = std::make_unique<Checkpoint>();
	to->pickups = player.pickups;
	to->augmentations = player.augmentations;
	to->health = player.health;
	to->energy = player.energy;
	to->weapon = player.weapon;
	to->weaponPickup = player.weaponPickup;
	to->endlessAmmunition = player.endlessAmmunition;
	to->hasEquipment = player.hasEquipment;
	if (player.objectiveManager)
		to->objectives = player.objectiveManager->save();
	to->restoreSticky = SaveStickyValues();
	to->variables = SaveGameVariables();
	return to;
}

SavedLevel saveLevel(const DX3Player& player, const CheckpointPlace& place) {
	SavedLevel to;
	to.place = place;
	for (const Scenario *scenario : SCENARIO_GetAll())
		if (scenario->active)
			to.scenarios.push_back(scenario->id);
	const auto placed = placedInstances();
	for (Instance *instance : InstanceManager::s_instances) {
		if (instance == player.instance || !placed.count(instance->introUniqueID))
			continue;
		const auto *drawable = drawableOf(*instance);
		SavedInstance saved {instance->position, instance->rotation, drawable && drawable->QueryNoDraw(), {}, {}, {}, {}, {}};
		if (const auto *light = lightOf(*instance))
			saved.light = light->GetState();
		if (const HealthSystem *health = HEALTH_Of(instance))
			saved.health = *health;
		if (auto *composite = UberObjectComposite::Get(instance)) {
			saved.uber = composite->GetState()->Save();
			saved.motions = composite->GetMotions();
			saved.highlightable = composite->GetHighlightable();
		}
		to.instances.emplace(instance->introUniqueID, std::move(saved));
	}
	to.volumes = SaveTriggerVolumes();
	to.patrols = PATROL_Save();
	to.soundRooms = gSoundRooms.GetChanges();
	to.hudHides = GAME_GetHudHides();
	to.hudGroups = GAME_GetHudGroups();
	to.controls = GAME_GetControls();
	to.failure = player.failure;
	to.stopsUpdates = player.stopsUpdates;
	to.graphs = SEQUENCER_Save();
	return to;
}

void restore(Instance& instance, const SavedInstance& from) {
	if (auto *composite = UberObjectComposite::Get(&instance)) {
		if (from.uber) {
			composite->GetState()->Restore(*from.uber);
			composite->RestoreMotions(from.motions);
			composite->RestoreHighlightable(from.highlightable);
		}
		return; // it is not drawn itself, and stays where it is
	}
	const Vector3 &a = instance.position, &b = from.position;
	if (instance.instanceDrawable && (a.x != b.x || a.y != b.y || a.z != b.z || instance.rotation.x != from.rotation.x ||
		instance.rotation.y != from.rotation.y || instance.rotation.z != from.rotation.z))
		G2Instance_Place(&instance, from.position, from.rotation);
	if (auto *drawable = drawableOf(instance); drawable && drawable->QueryNoDraw() != from.hidden)
		SetInstanceVisible(&instance, !from.hidden);
	// Retail only keeps what is switched off and whether the light is dark (0x6ED590), and forgets other animations
	if (auto *light = lightOf(instance); light && from.light)
		light->SetState(*from.light);
	if (HealthSystem *health = HEALTH_Of(&instance); health && from.health) {
		*health = *from.health;
		if (health->IsDead() || health->IsUnconscious())
			MOVEMENT_Fall(&instance);
	}
}

void restoreInstances(const SavedLevel& from, const DX3Player& player) {
	const auto placed = placedInstances();
	const auto before = InstanceManager::s_instances; // the list changes
	for (Instance *instance : before)
		if (instance != player.instance && placed.count(instance->introUniqueID) && !from.instances.count(instance->introUniqueID))
			RemoveInstance(instance); // the player took it, or a script removed it
	for (auto& [id, saved] : from.instances) {
		Instance *instance = Instance::Find(id);
		if (const auto it = placed.find(id); !instance && it != placed.end())
			instance = Instance::IntroduceInstance(it->second.intro, it->second.unit, /*force=*/ true);
		if (instance)
			restore(*instance, saved);
	}
}

// What a checkpoint could not bring back. Retail waits for videos and cinematics (0x73C590), and keeps the rest
bool isBusy() {
	return icarus::video::active() || (g_cinematics && g_cinematics->IsAnyPlaying()) || BRIEFING_IsAnyPlaying() || !SEQUENCER_CanSave() ||
		GAME_IsFading() || GAME_GetFade() > 0.f || GAME_IsPlayerLocked() || GAME_IsMovePending() || SCREEN_Get() || STREAM_IsLoading();
}

}

void CHECKPOINT_LevelStarts() {
	DX3Player *player = getPlayer();
	checkpoint = player ? save(*player) : nullptr;
	sinceLast = 0.f;
}

void CHECKPOINT_Update(float seconds, const CheckpointPlace& place, bool stands) {
	sinceLast += seconds;
	DX3Player *player = getPlayer();
	if (!GAME_IsCheckpointRequested() || sinceLast < minSeconds || !stands || !player || !player->instance || isBusy())
		return;
	checkpoint = save(*player);
	checkpoint->level = saveLevel(*player, place);
	sinceLast = 0.f;
	GAME_CheckpointTaken();
	fprintf(stderr, "Checkpoint: taken at %.0f %.0f %.0f\n", place.feet.x, place.feet.y, place.feet.z);
}

void CHECKPOINT_RestorePlayer() {
	DX3Player *player = getPlayer();
	if (!checkpoint || !player)
		return;
	player->pickups = checkpoint->pickups;
	player->augmentations = checkpoint->augmentations;
	player->health = checkpoint->health;
	player->energy = checkpoint->energy;
	player->weapon = checkpoint->weapon;
	player->weaponPickup = checkpoint->weaponPickup;
	player->endlessAmmunition = checkpoint->endlessAmmunition;
	player->hasEquipment = checkpoint->hasEquipment;
	if (player->objectiveManager)
		player->objectiveManager->restore(checkpoint->objectives);
	checkpoint->restoreSticky();
	RestoreGameVariables(checkpoint->variables);
}

bool CHECKPOINT_RestoreLevel(CheckpointPlace& place) {
	DX3Player *player = getPlayer();
	if (!checkpoint || !checkpoint->level || !player)
		return false;
	const SavedLevel& from = *checkpoint->level;
	for (Scenario *scenario : SCENARIO_GetAll()) {
		bool active = false;
		for (uint32_t id : from.scenarios)
			active |= id == scenario->id;
		active ? scenario->Start() : scenario->Stop(false);
	}
	SCENARIO_Update();
	restoreInstances(from, *player);
	PATROL_Restore(from.patrols);
	gSoundRooms.Restore(from.soundRooms);
	RestoreTriggerVolumes(from.volumes);
	while (GAME_GetHudHides())
		GAME_ShowHud();
	for (int i = 0; i < from.hudHides; i++)
		GAME_HideHud();
	GAME_SetHudGroup(from.hudGroups.empty() ? 0 : from.hudGroups[0]);
	for (size_t i = 1; i < from.hudGroups.size(); i++)
		GAME_PushHudGroup(from.hudGroups[i]);
	GAME_SetControls(from.controls);
	PLAYER_SetFailure(from.failure);
	player->stopsUpdates = from.stopsUpdates;
	GAME_HidePlayer(false);
	SEQUENCER_Restore(from.graphs); // last, the others can tell graphs about what they do
	GAME_LockPlayer(false);
	GAME_Fade(true, 0.f); // doors move to their places meanwhile
	GAME_Fade(false, 1.5f);
	sinceLast = 0.f;
	place = from.place;
	return true;
}

void CHECKPOINT_Clear() { checkpoint = nullptr; }
