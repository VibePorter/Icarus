#include <cmath>
#include <cstdio>
#include "WeaponSmoke.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "game/Actor/HealthUpdate.h"
#include "game/DX3Player.h"
#include "game/GameState.h"

using namespace cdc;

namespace {

constexpr uint32_t bodySegment = 3, headSegment = 14; // of all people

struct Aim { Instance *person = nullptr; Vector eyes {}; float yaw = 0.f, pitch = 0.f; };
enum Stage { Wall, Body, Head, Rest };

int stage = Wall;
uint32_t frame = 0, target = 0, before = 0;
float healthBefore = 0.f;
bool passed[3] {}, shown = true;

bool segmentOf(Instance *person, uint32_t segment, Vector& at) {
	const Matrix *matrices = person->GetTransformComponent().m_matrix;
	if (!matrices)
		return false;
	at = {matrices[segment].m[3][0], matrices[segment].m[3][1], matrices[segment].m[3][2] + (segment == headSegment ? 30.f : 0.f), 1.f}; // the joint is below the face
	return true;
}

// A place from where the line to somebody is free, or ends at the level
bool findPlace(uint32_t segment, bool behindWall, Aim& aim) {
	for (Instance *person : InstanceManager::s_instances) {
		const HealthSystem *health = person->objectFamilyId == 0x53 ? HEALTH_Of(person) : nullptr;
		Vector at;
		if (!health || health->IsDead() || health->invulnerable || health->immortal || health->Total() > 100.f || !segmentOf(person, segment, at))
			continue;
		for (int i = 0; i < 16; i++) {
			const float angle = i * 0.3926991f, away = behindWall ? 2500.f : 700.f;
			const Vector eyes {at.x + std::cos(angle) * away, at.y + std::sin(angle) * away, at.z + 60.f, 1.f};
			const uint32_t ignored[] = {uint32_t(PlayerPair::s_pair->getPlayer()->instance->introUniqueID)};
			CollisionHit hit;
			if (!COLLISION_Line(eyes, at, {CollisionQuery::SIGHT, ignored, 1}, hit) ||
				(behindWall ? hit.instance || hit.fraction < 0.1f || hit.fraction > 0.8f : hit.instance != uint32_t(person->introUniqueID)))
				continue;
			bool wide = true; // a shot goes a bit to the side
			for (int j = 0; behindWall && wide && j < 4; j++) {
				const float side = j == 0 ? 80.f : j == 1 ? -80.f : 0.f, up = j == 2 ? 80.f : j == 3 ? -80.f : 0.f;
				const Vector past {at.x - std::sin(angle) * side, at.y + std::cos(angle) * side, at.z + up, 1.f};
				wide = COLLISION_Line(eyes, past, {CollisionQuery::SIGHT, ignored, 1}, hit) && !hit.instance;
			}
			if (!wide)
				continue;
			const float x = at.x - eyes.x, y = at.y - eyes.y, z = at.z - eyes.z;
			aim = {person, eyes, std::atan2(x, -y), std::atan2(z, std::hypot(x, y))};
			return true;
		}
	}
	return false;
}

}

WeaponSmoke WEAPON_SmokeUpdate(const WeaponView& view, const WeaponSmokeGame& game) {
	constexpr uint32_t start = 180, period = 60, limit = 7000;
	WeaponHud hud;
	if (++frame < start)
		return WeaponSmoke::Running;
	GAME_LockPlayer(false); // the beginning of a level can hold the player
	if (frame > limit || !WEAPON_GetHud(hud)) {
		fprintf(stderr, "Weapon smoke: %s\n", frame > limit ? "took too long" : "no weapon");
		return WeaponSmoke::Failed;
	}
	if (frame > start && !hud.shown && shown) {
		fprintf(stderr, "Weapon smoke: the arms and the pistol are not shown\n");
		shown = false;
	}
	const uint32_t step = (frame - start) % period;
	Instance *person = target ? Instance::Find(target) : nullptr;
	const HealthSystem *health = HEALTH_Of(person);
	if (step == 0) {
		if (target && health) {
			if (stage == Wall && hud.loaded + hud.reserve < before) {
				passed[Wall] = health->Total() == healthBefore;
				stage++, target = 0;
			} else if ((stage == Body || stage == Head) && health->IsDead()) {
				passed[stage] = true;
				fprintf(stderr, "Weapon smoke: person %x is dead\n", person->introUniqueID);
				stage++, target = 0;
			}
		}
		if (stage == Rest)
			game.look(view.position, 0.f, -1.2f); // the floor gets the rest
		else {
			Aim aim;
			if (!findPlace(stage == Head ? headSegment : bodySegment, stage == Wall, aim)) {
				fprintf(stderr, "Weapon smoke: nobody to shoot at in stage %d\n", stage);
				stage++, target = 0;
			} else {
				if (!target || target != uint32_t(aim.person->introUniqueID))
					fprintf(stderr, "Weapon smoke: stage %d, person %x\n", stage, aim.person->introUniqueID);
				target = aim.person->introUniqueID;
				healthBefore = HEALTH_Of(aim.person)->Total();
				before = hud.loaded + hud.reserve;
				game.look(aim.eyes, aim.yaw, aim.pitch);
			}
		}
	}
	if (step == 10) {
		if (frame < start + period)
			fprintf(stderr, "Weapon smoke: looks along %.2f %.2f %.2f\n", view.forward.x, view.forward.y, view.forward.z);
		game.button(true);
	}
	if (step == 14)
		game.button(false);
	if (stage < Rest || hud.loaded || hud.reserve || step != period - 1)
		return WeaponSmoke::Running;
	const bool all = passed[Wall] && passed[Body] && passed[Head] && shown;
	fprintf(stderr, "Weapon smoke: wall %d, body %d, head %d, and the pistol is empty\n", passed[Wall], passed[Body], passed[Head]);
	return all ? WeaponSmoke::Passed : WeaponSmoke::Failed;
}
