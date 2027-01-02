#include <cstdio>
#include "HealthUpdate.h"
#include "MovementUpdate.h"
#include "cdcResource/CharacterData.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/UserDataComponent.h"
#include "game/DX3Player.h"
#include "game/dtp/objecttypes/npcintro.h"

namespace {

struct Npc final : InstanceUserData {
	HealthSystem health;
};

DX3Player *playerOf(const Instance *instance) {
	DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	return player && instance && player->instance == instance ? player : nullptr;
}

const HealthData *dataOf(const Instance *instance) {
	const auto *character = instance->object ? instance->object->character : nullptr;
	return character && character->health.max > 0.f ? &character->health : nullptr;
}

void tell(Instance *instance, HealthSystem::Result result) {
	if (result != HealthSystem::Died && result != HealthSystem::KnockedOut)
		return;
	const bool died = result == HealthSystem::Died;
	if (playerOf(instance))
		fprintf(stderr, "Health: the player died\n");
	else // TODO: scripts and graphs hear of it, and others see it
		fprintf(stderr, "Health: person %x %s\n", instance->introUniqueID, died ? "died" : "was knocked out");
	if (!playerOf(instance))
		MOVEMENT_Fall(instance, !died);
}

}

HealthSystem *HEALTH_Of(const Instance *instance) {
	HealthSystem *health = nullptr;
	if (DX3Player *player = playerOf(instance))
		health = &player->health;
	else if (instance && instance->objectFamilyId == 0x53 && instance->userDataComponent)
		if (auto *npc = dynamic_cast<Npc*>(instance->userDataComponent->userData))
			health = &npc->health;
	return health && health->IsSetUp() ? health : nullptr;
}

void HEALTH_InitPlayer(Instance *instance, bool fresh) {
	DX3Player *player = playerOf(instance);
	if (!player || (!fresh && player->health.IsSetUp() && !player->health.IsDead()))
		return;
	player->health = {};
	if (const HealthData *data = dataOf(instance))
		player->health.Setup(*data, true);
	else
		fprintf(stderr, "Health: the object of the player has no usable data, so nothing can hurt them\n");
}

void HEALTH_InitNpc(Instance *instance, GameTracker*) {
	const HealthData *data = dataOf(instance);
	if (!data)
		return;
	auto *npc = new Npc();
	const auto *intro = static_cast<const dtp::IntroDataNpc*>(instance->introData);
	if (intro && intro->type == dtp::IntroDataNpc::kType)
		npc->health.Setup(*data, false, intro->flags & 4 ? (intro->health > 0.f ? intro->health : 0.f) : -1.f, intro->flags & 1, intro->flags & 2);
	else
		npc->health.Setup(*data, false);
	UserDataComponent::CreateIfNeeded(instance)->userData = npc;
}

void HEALTH_Damage(Instance *instance, float amount, uint32_t type) {
	if (HealthSystem *health = HEALTH_Of(instance))
		tell(instance, health->Damage(amount, type));
}

void HEALTH_Kill(Instance *instance, uint32_t type) {
	if (HealthSystem *health = HEALTH_Of(instance))
		tell(instance, health->Kill(type));
}

void HEALTH_Land(Instance *instance, float height) {
	if (HealthSystem *health = HEALTH_Of(instance))
		tell(instance, health->Land(height));
}

void HEALTH_Update(float seconds) {
	for (Instance *instance : InstanceManager::s_instances)
		if (HealthSystem *health = HEALTH_Of(instance)) {
			const DX3Player *player = playerOf(instance);
			if (!player || !player->stopsUpdates)
				health->Update(seconds);
		}
}
