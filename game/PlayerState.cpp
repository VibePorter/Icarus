#include <cstdio>
#include "PlayerState.h"
#include "DX3Player.h"
#include "GameState.h"
#include "game/Actor/AugmentationSystem.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"

extern GlobalPlayerInfo *globalPlayerInfo;

namespace {

DX3Player *getPlayer() { return PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr; }

const UpgradeInfo *getInfo() { return globalPlayerInfo ? globalPlayerInfo->upgradeInfo : nullptr; }

void replaceValues(bool failed) {
	if (AugmentationSystem *system = AugmentationSystem::s_instance)
		failed && getInfo() ? system->Override(*getInfo()) : system->EndOverride();
}

void endEffect(DX3Player& player) { // 0x789880
	if (player.failure.showsEffect)
		GAME_PopHudGroup();
	player.failure.showsEffect = false;
}

}

EnergyValues PLAYER_GetEnergyValues() {
	EnergyValues values;
	if (const AugmentationSystem *system = AugmentationSystem::s_instance) {
		values.delay = system->getFloat(kEnergyRegenDelay);
		values.pointsPerCell = system->getFloat(kEnergyPointsPerCell);
		values.cells = system->getUint(kEnergyNumOfCells);
		values.rate = system->getFloat(kEnergyRechargeRate);
	}
	values.delay *= HealthSystem::difficulty.energyDelay;
	values.rate *= HealthSystem::difficulty.energyRate;
	values.hardest = HealthSystem::isHardest;
	return values;
}

void PLAYER_Update(float seconds) {
	DX3Player *player = getPlayer();
	if (!player || !player->instance || player->stopsUpdates || !(seconds > 0.f))
		return;
	AugmentationFailure& failure = player->failure;
	if (failure.active && failure.time >= 0.f && (failure.time -= seconds) <= 0.f) // 0x65C280
		PLAYER_RestoreAugmentations();
	if (failure.showsEffect && failure.effectTime >= 0.f && (failure.effectTime -= seconds) <= 0.f)
		endEffect(*player);
	player->energy.Update(seconds, PLAYER_GetEnergyValues());
}

void PLAYER_FailAugmentations(float seconds) {
	DX3Player *player = getPlayer();
	if (!player || seconds != seconds || (seconds >= 0.f && player->failure.active && player->failure.time < 0.f)) // without end stays so
		return;
	player->failure.active = true;
	player->failure.time = seconds < 0.f ? -1.f : seconds;
	replaceValues(true);
}

void PLAYER_RestoreAugmentations() { // TODO: retail also tells others, with message 1BD
	if (DX3Player *player = getPlayer())
		player->failure.active = false;
	replaceValues(false);
}

void PLAYER_StartEffect(uint32_t id) { // TODO: its pictures and sounds
	DX3Player *player = getPlayer();
	const UpgradeInfo *info = getInfo();
	for (uint32_t i = 0; player && info && i < info->numEffects; i++) {
		const PlayerEffect& effect = info->effects[i];
		if (effect.id != id)
			continue;
		endEffect(*player);
		GAME_PushHudGroup(id == 5 ? 20 : id == 6 ? 19 : 14);
		player->failure.showsEffect = true;
		player->failure.effectTime = effect.duration;
		if (effect.flags & 0xFF)
			PLAYER_FailAugmentations(effect.duration);
		return;
	}
	if (player)
		fprintf(stderr, "Player: there is no effect %u\n", id);
}

void PLAYER_SetFailure(const AugmentationFailure& failure) {
	if (DX3Player *player = getPlayer())
		player->failure = failure;
	replaceValues(failure.active);
}
