#include <cmath>
#include <cstdio>
#include <unordered_map>
#include "Awareness.h"
#include "EnemyUpdate.h"
#include "cdc/dtp/lookat.h"
#include "cdc/dtp/npcmovement.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimGraph.h"
#include "cdcCollide/Walk.h"
#include "cdcMath/VectorInlines.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/DTPTypes.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"
#include "game/Actor/HealthUpdate.h"
#include "game/Actor/MovementUpdate.h"
#include "game/Actor/PathFollower.h"
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/dtp/objecttypes/npcintro.h"

using namespace cdc;

extern GlobalDatabase *globalDatabase;

namespace {

const dtp::IntroDataNpc *introOf(const Instance& person) {
	const auto *intro = static_cast<const dtp::IntroDataNpc*>(person.introData);
	return intro && intro->type == dtp::IntroDataNpc::kType ? intro : nullptr;
}

// 0x64C150. TODO: retail also lets others become hostile, by what the player does and where they are
bool isHostile(const Instance& person) {
	const auto *intro = introOf(person);
	return intro && globalDatabase && globalDatabase->factions && intro->faction < globalDatabase->numFactions &&
		globalDatabase->factions[intro->faction].attitude == Faction::HostileToPlayer;
}

const dtp::NpcSettings *settingsOf(const Instance& person) { // 0x63A4B0
	const auto *intro = introOf(person);
	const Object *object = person.object;
	const dtp::NpcMovement *own = object && object->dtpData ? AnimGraph_Movement(*object->dtpData) : nullptr;
#ifdef ICARUS_NATIVE_RESOURCES
	if (intro && intro->settings)
		if (const auto *settings = getDtp<dtp::NpcSettings>(intro->settings))
			return settings;
	return own && own->settings ? getDtp<dtp::NpcSettings>(own->settings) : nullptr;
#else
	return intro && intro->settings ? intro->settings : own ? own->settings : nullptr;
#endif
}

// 0x649880: in the shape, and nothing between the eyes and a part of the body. Retail takes three bones
// of the player, here it is the eyes and the middle of the body
bool sees(const Instance& person, const Instance& player, const Matrix& eye, const SightShape& shape, VectorArg feet, VectorArg eyes) {
	if (!shape.Contains(eye, feet))
		return false;
	const Vector from {eye.m[3][0], eye.m[3][1], eye.m[3][2], 0.f};
	const uint32_t ignored[] {uint32_t(person.introUniqueID), uint32_t(player.introUniqueID)};
	for (float part : {1.f, 0.6f}) {
		CollisionHit hit;
		if (!COLLISION_Line(from, feet + (eyes + -feet) * part, {CollisionQuery::SIGHT, ignored, 2}, hit))
			return true;
	}
	return false;
}

// A small part of what the goals of retail do (FaceThreat and SeekLostTarget)
void act(Instance& person, const Awareness& mind, bool changed) {
	if (!mind.knowsPlace || !MOVEMENT_IsFree(&person))
		return;
	if (mind.state == AiState::LostTarget) {
		if (changed)
			MOVEMENT_WalkTo(&person, mind.lastSeen);
		return;
	}
	if (mind.state != AiState::Hostile && mind.state != AiState::Suspicious)
		return;
	if (changed)
		MOVEMENT_Stop(&person);
	constexpr float pi = 3.14159265f, tolerance = 0.25f; // an assumption
	const float yaw = PathFollower::YawTo(mind.lastSeen + -person.position, person.rotation.z);
	if (!MOVEMENT_IsBusy(&person) && std::fabs(std::remainder(yaw - person.rotation.z, 2.f * pi)) > tolerance)
		MOVEMENT_TurnTo(&person, mind.lastSeen);
}

}

void ENEMY_Update(Instance *player, VectorArg feet, VectorArg eyes, float seconds) {
	struct Enemy {
		Awareness mind;
		uint32_t met = 0;
	};
	static std::unordered_map<int32_t, Enemy> enemies; // by id
	static uint32_t frame = 0;
	if (seconds <= 0.f)
		return;
	frame++;
	const HealthSystem *playerHealth = player ? HEALTH_Of(player) : nullptr;
	const bool target = player && !(playerHealth && playerHealth->IsDead());
	for (Instance *person : InstanceManager::s_instances) {
		if (person->objectFamilyId != 0x53 || !isHostile(*person) || !person->object || !person->object->character)
			continue;
		const SightData& sight = person->object->character->sight;
		const auto *anim = person->animComponentV2;
		const HealthSystem *health = HEALTH_Of(person);
		if (!anim || !anim->matrices || !anim->model || sight.eyeBone < 0 || sight.eyeBone >= int32_t(anim->model->oldNumSegments) ||
			anim->HasFallen() || (health && (health->IsDead() || health->IsUnconscious())))
			continue;
		const dtp::NpcSettings *settings = settingsOf(*person);
		if (!settings)
			continue;
		const auto [it, isNew] = enemies.try_emplace(person->introUniqueID);
		Enemy& enemy = it->second;
		enemy.met = frame;
		if (isNew)
			fprintf(stderr, "Enemy %x: looks for the player\n", person->introUniqueID);
		if (!enemy.mind.Wait(seconds))
			continue;
		const Vector to = feet + -person->position;
		const bool seen = target && sees(*person, *player, anim->matrices[sight.eyeBone], enemy.mind.Shape(sight), feet, eyes);
		const float distance = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
		const bool changed = enemy.mind.Look(seen, feet, distance, *settings);
		if (changed)
			fprintf(stderr, "Enemy %x: %s, %.1f m away\n", person->introUniqueID, AiStateName(enemy.mind.state), distance / walkMetre);
		act(*person, enemy.mind, changed);
	}
	for (auto it = enemies.begin(); it != enemies.end();)
		it = it->second.met == frame ? std::next(it) : enemies.erase(it);
}
