#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "Awareness.h"
#include "BurstFire.h"
#include "CoverChoice.h"
#include "EnemyUpdate.h"
#include "cdc/dtp/admd.h"
#include "cdc/dtp/lookat.h"
#include "cdc/dtp/npcmovement.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimGraph.h"
#include "cdcCollide/Walk.h"
#include "cdcMath/VectorInlines.h"
#include "cdcResource/CharacterData.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/DTPTypes.h"
#include "cdcSound/SoundPlex.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"
#include "cdcObjects/UberObject.h"
#include "game/Actor/HealthUpdate.h"
#include "game/Actor/MovementUpdate.h"
#include "game/Actor/PathFollower.h"
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"
#include "game/GameState.h"
#include "game/Weapon/WeaponKinds.h"
#include "game/Weapon/WeaponUpdate.h"
#include "game/dtp/objecttypes/npcintro.h"
#include "game/dtp/weaponsettings.h"

using namespace cdc;

extern GlobalDatabase *globalDatabase;
extern GlobalPlayerInfo *globalPlayerInfo;

namespace {

constexpr float pi = 3.14159265f;
// Not from retail
constexpr float bodyHeight = 629.f, bodyRadius = 0.25f * walkMetre; // of the player, at most up to the eyes and a bit
constexpr float aimTolerance = 0.35f; // how far to the side they can shoot
constexpr uint32_t burstRow = 1; // retail has goals for short, medium and long bursts

struct Enemy {
	Awareness mind;
	BurstFire fire;
	SoundHandle sound; // of an automatic weapon
	const NpcWeapon *weapon = nullptr;
	float health = 0.f; // in the last frame
	bool sees = false, isFree = false; // in the last look. Free: no friend is in the line of fire
	uint32_t met = 0;

	CoverFight fight;
	const dtp::CoverPoint *cover = nullptr; // taken, of a loaded level
	Vector stand {}, out {}; // behind it, and where they shoot
	bool hides = false; // can be out of sight there
	uint32_t crouches = 0; // to hide, with the animations of this weapon object. 0 if standing is enough, or not possible
	float coverWait = 0.f; // until they look for one again
	std::vector<const dtp::CoverPoint*> failed;
};
std::unordered_map<int32_t, Enemy> enemies; // by id
float shotNoise = 0.f; // since the last update
struct Lasting {
	Disturbance what;
	std::unordered_set<int32_t> noticed; // people
};
std::vector<Disturbance> disturbances; // since the last update
std::unordered_map<uint32_t, Lasting> lasting; // by object
std::unordered_set<int32_t> noticed; // people whom a script told about the player, since the last update

float random01() {
	static std::minstd_rand generator{std::random_device{}()};
	return std::uniform_real_distribution<float>(0.f, 1.f)(generator);
}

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

// 0x7AF570: the way there counts, not the walls. TODO: closed doors make it longer, see action 0x36 of uber objects
bool hears(const Instance& person, VectorArg at, float radius) {
	const Vector to = at + -person.position;
	return radius > 0.f && to.x * to.x + to.y * to.y + to.z * to.z <= radius * radius && MOVEMENT_Distance(person.position, at, true) <= radius;
}

bool ignores(const dtp::NpcSettings& settings, uint32_t kind) { // 0x790090
	const uint32_t *end = settings.ignoredNoises + settings.numIgnoredNoises;
	return settings.ignoredNoises && std::find(settings.ignoredNoises, end, kind) != end;
}

// 0x7A32A0. TODO: retail also asks what they know already, and some do not mind what the player may do
bool notices(const Instance& person, const Disturbance& what, const dtp::NpcSettings& settings, const Matrix& eye, const SightShape& shape) {
	if (ignores(settings, what.kind))
		return false;
	if (!what.isSeen)
		return hears(person, what.at, what.radius);
	if (!shape.Contains(eye, what.at))
		return false;
	const uint32_t ignored[] {uint32_t(person.introUniqueID), what.object};
	CollisionHit hit;
	return !COLLISION_Line({eye.m[3][0], eye.m[3][1], eye.m[3][2], 0.f}, what.at, {CollisionQuery::SIGHT, ignored, 2}, hit);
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
	constexpr float tolerance = 0.25f; // an assumption
	const float yaw = PathFollower::YawTo(mind.lastSeen + -person.position, person.rotation.z);
	if (!MOVEMENT_IsBusy(&person) && std::fabs(std::remainder(yaw - person.rotation.z, 2.f * pi)) > tolerance)
		MOVEMENT_TurnTo(&person, mind.lastSeen);
}

// 0x66F8F0. Their inventory is not built, so they have this weapon and rounds without end
const NpcWeapon *weaponOf(const Instance& person) {
	const auto *intro = introOf(person);
	if (!intro || !intro->items || intro->weapon < 0 || uint32_t(intro->weapon) >= intro->numItems)
		return nullptr;
	const uint32_t pickup = intro->items[intro->weapon].pickup;
	const NpcWeapon *weapon = WEAPON_FindNpcWeapon(pickup);
	if (!weapon)
		fprintf(stderr, "Enemy %x: does not shoot, the weapon %u is not known\n", person.introUniqueID, pickup);
	else if (const uint32_t object = objectIdByName(weapon->object))
		requestObjectNormal(object); // stays loaded, for the sound
	return weapon;
}

bool isFriendBetween(const Instance& person, const Instance& player, VectorArg from, VectorArg to) { // 0x78C860 looks at a wider space
	const uint32_t ignored[] {uint32_t(person.introUniqueID), uint32_t(player.introUniqueID)};
	CollisionHit hit;
	if (!COLLISION_Line(from, to, {CollisionQuery::SIGHT, ignored, 2}, hit) || !hit.instance)
		return false;
	const Instance *other = Instance::Find(hit.instance);
	return other && other->objectFamilyId == 0x53;
}

void silence(Enemy& enemy, SoundTypes::EndType type) {
	if (enemy.sound.isSet() && *enemy.sound)
		enemy.sound->End(type);
	enemy.sound = SoundHandle();
}

void playShot(Enemy& enemy, VectorArg at) {
	if (enemy.weapon->isLoop && enemy.sound.isSet() && *enemy.sound)
		return;
	auto *data = static_cast<dtp::SoundPlex*>(DTPDataSection::getPointer(enemy.weapon->fireSound));
	if (!data) // not loaded yet
		return;
	SoundHandle sound = SOUND_StartPaused(data, 0.f);
	if (!sound.isSet() || !*sound)
		return;
	sound->SetPosition(at);
	sound->controls3d.playbackType = 0x101; // 3D
	if (enemy.weapon->isLoop)
		enemy.sound = sound;
}

void shoot(const Instance& person, Instance& player, const dtp::WeaponSettings& settings, VectorArg from, VectorArg feet, VectorArg eyes) {
	const float spread = PersonSpread(settings, globalPlayerInfo ? globalPlayerInfo->fieldOfView : 75.f, HealthSystem::difficulty.unknown0);
	const Vector chest = feet + (eyes + -feet) * 0.75f;
	const uint32_t ignored[] {uint32_t(person.introUniqueID), uint32_t(player.introUniqueID)};
	for (uint32_t i = 0; i < std::clamp(settings.bullets, 1u, 32u); i++) {
		const Vector direction = ShotDirection(settings, from, chest, spread, random01(), random01(), random01());
		const Vector end = from + direction * settings.range;
		CollisionHit hit;
		const bool isStopped = COLLISION_Line(from, end, {CollisionQuery::SIGHT, ignored, 2}, hit);
		float fraction;
		if (ShotHitsBody(from, end, feet, std::min(bodyHeight, eyes.z - feet.z + 0.1f * walkMetre), bodyRadius, fraction) && (!isStopped || fraction < hit.fraction)) {
			const HealthSystem *health = HEALTH_Of(&player);
			const float before = health ? health->Total() : 0.f;
			HEALTH_Damage(&player, settings.damage, settings.damageType);
			fprintf(stderr, "Enemy %x: hits the player, health %.1f -> %.1f\n", person.introUniqueID, before, health ? health->Total() : 0.f);
		} else if (isStopped) { // other people are not hurt
			const Instance *other = hit.instance ? Instance::Find(hit.instance) : nullptr;
			WEAPON_ShowHit(settings, hit, from + (end + -from) * hit.fraction, other && other->objectFamilyId == 0x53);
			if (other)
				UBEROBJECT_Hurt(hit.instance, settings.damage, settings.damageType, false);
		}
	}
}

// Of all levels that are loaded now
std::vector<const dtp::CoverPoint*> coverPoints() {
	std::vector<const dtp::CoverPoint*> points;
	for (const StreamUnit& unit : StreamTracker)
		if (const auto *admd = unit.used && unit.IsLoaded() && unit.level ? unit.level->admdData : nullptr; admd && admd->coverPoints)
			for (uint32_t i = 0; i < admd->numCoverPoints; i++)
				points.push_back(&admd->coverPoints[i]);
	return points;
}

bool isLoaded(const dtp::CoverPoint *point) {
	const auto at = reinterpret_cast<uintptr_t>(point);
	for (const StreamUnit& unit : StreamTracker)
		if (const auto *admd = unit.used && unit.IsLoaded() && unit.level ? unit.level->admdData : nullptr; admd && admd->coverPoints)
			if (const auto first = reinterpret_cast<uintptr_t>(admd->coverPoints); at >= first && at - first < size_t(admd->numCoverPoints) * sizeof(*point))
				return true;
	return false;
}

void leaveCover(Enemy& enemy) {
	enemy.cover = nullptr;
	enemy.fight.Leave();
}

// Over low cover they shoot from where they hide
Vector outOf(const dtp::CoverPoint& point, VectorArg otherwise, VectorArg threat) {
	Vector from;
	if ((point.flags & dtp::CoverPoint::Over) || !COVERPOINT_ShootFrom(point, threat, from))
		return otherwise;
	return {from.x, from.y, point.position[2], 0.f};
}

bool isDown(const Enemy& enemy) { return enemy.cover && enemy.crouches && enemy.fight.Now() == CoverFight::Step::Hidden; }

bool takeCover(Instance& person, Enemy& enemy, const dtp::CoverPoint& point, VectorArg threat) {
	enemy.stand = COVERPOINT_StandAt(point, person.position, threat);
	const bool isLow = COVERPOINT_IsLow(point);
	const uint32_t object = isLow && enemy.weapon ? objectIdByName(enemy.weapon->object) : 0;
	enemy.crouches = object && person.animComponentV2->CanCrouch(object) ? object : 0;
	enemy.hides = !isLow || enemy.crouches;
	enemy.out = enemy.hides ? outOf(point, enemy.stand, threat) : enemy.stand;
	if (!MOVEMENT_WalkTo(&person, enemy.stand, true))
		return false;
	enemy.cover = &point;
	enemy.fight.Take(enemy.crouches ? CoverFight::hideLow : CoverFight::hide);
	const Vector way = enemy.stand + -person.position;
	fprintf(stderr, "Enemy %x: takes cover %.1f m away%s\n", person.introUniqueID, std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z) / walkMetre,
		!enemy.hides ? ", too low to hide" : enemy.crouches ? ", crouches there" : "");
	return true;
}

// The offensive search of retail, 0x79D070. `looked` is whether this is a frame in which they look
void useCover(Instance& person, Instance *player, bool target, Enemy& enemy, const dtp::NpcSettings& settings, VectorArg body, bool looked, float seconds) {
	constexpr float retry = 2.f, arrived = 1.f * walkMetre; // ours
	const auto *weapon = enemy.weapon ? getDtp<dtp::WeaponSettings>(enemy.weapon->settings) : nullptr;
	if (enemy.cover && !isLoaded(enemy.cover))
		leaveCover(enemy);
	if (!target || !weapon || enemy.mind.state != AiState::Hostile || !enemy.mind.knowsPlace || GAME_IsPlayerLocked() || !MOVEMENT_IsFree(&person)) {
		leaveCover(enemy);
		enemy.failed.clear();
		enemy.coverWait = 0.f;
		return;
	}
	const Vector threat = enemy.mind.lastSeen;
	if (enemy.cover && (enemy.hides || enemy.fight.Now() == CoverFight::Step::Going)) {
		const Vector goal = enemy.fight.Now() == CoverFight::Step::GoingOut ? enemy.out : enemy.stand, left = goal + -person.position;
		const auto isOnSpot = [&] { return enemy.out.x == enemy.stand.x && enemy.out.y == enemy.stand.y; };
		const bool rises = enemy.fight.Now() == CoverFight::Step::GoingOut && person.animComponentV2->Crouched() > 0.f;
		switch (enemy.fight.Update(MOVEMENT_IsBusy(&person) || rises, std::hypot(left.x, left.y) <= arrived, enemy.fire.IsFiring(), seconds)) {
		case CoverFight::Order::GoOut:
			if (COVERPOINT_Faces(*enemy.cover, threat)) // they may have moved
				enemy.out = outOf(*enemy.cover, enemy.out, threat);
			if (!isOnSpot())
				MOVEMENT_WalkTo(&person, enemy.out);
			break;
		case CoverFight::Order::GoBack:
			if (!isOnSpot())
				MOVEMENT_WalkTo(&person, enemy.stand);
			break;
		case CoverFight::Order::GiveUp:
			fprintf(stderr, "Enemy %x: gives up their cover\n", person.introUniqueID);
			enemy.failed.push_back(enemy.cover);
			leaveCover(enemy);
			break;
		default:
			break;
		}
	}
	if (isDown(enemy) && !MOVEMENT_IsBusy(&person)) { // their back is to the wall only if they face it
		const Vector wall {enemy.cover->facing[0], enemy.cover->facing[1], 0.f, 0.f};
		if (std::fabs(std::remainder(PathFollower::YawTo(wall * walkMetre, person.rotation.z) - person.rotation.z, 2.f * pi)) > 0.1f)
			MOVEMENT_TurnTo(&person, person.position + wall * walkMetre);
	}
	enemy.coverWait -= seconds;
	if (!looked || enemy.coverWait > 0.f)
		return;

	CoverSearch search;
	search.self = person.position;
	search.threat = threat;
	search.current = enemy.cover;
	search.nearest = weapon->nearestPeople;
	search.farthest = weapon->rangePeople;
	search.bandNear = weapon->bandNear;
	search.bandFar = weapon->bandFar;
	search.way = settings.coverWay;
	search.keepAway = settings.coverKeepAway;
	search.spacing = settings.coverSpacing;
	search.failed = enemy.failed;
	std::vector<Vector> friends;
	for (const auto& [id, other] : enemies) {
		const Instance *instance = id == int32_t(person.introUniqueID) ? nullptr : Instance::Find(id);
		if (!instance)
			continue;
		friends.push_back(instance->position);
		if (other.cover)
			search.taken.push_back(other.cover);
	}
	const float angle = std::atan(PersonSpread(*weapon, globalPlayerInfo ? globalPlayerInfo->fieldOfView : 75.f, HealthSystem::difficulty.unknown0));
	const Vector chest = threat + Vector {0.f, 0.f, 0.75f * body.z, 0.f};
	search.findWay = MOVEMENT_FindWay;
	search.isFriendBetween = [&](VectorArg place) { return COVER_IsFriendBetween(place, threat, friends, angle); };
	search.isClear = [&](VectorArg from, Vector& hitAt) { // other people do not count here
		const uint32_t ignored[] {uint32_t(person.introUniqueID), uint32_t(player->introUniqueID)};
		CollisionHit hit;
		if (!COLLISION_Line(from, chest, {CollisionQuery::SIGHT, ignored, 2}, hit))
			return true;
		if (const Instance *other = hit.instance ? Instance::Find(hit.instance) : nullptr; other && other->objectFamilyId == 0x53)
			return true;
		hitAt = from + (chest + -from) * hit.fraction;
		return false;
	};
	if (enemy.cover && COVER_IsStillGood(search))
		return;
	enemy.coverWait = retry;
	const dtp::CoverPoint *best = COVER_Choose(search, coverPoints());
	if (best && best == enemy.cover)
		return;
	if (enemy.cover) {
		fprintf(stderr, "Enemy %x: leaves their cover, %s\n", person.introUniqueID, best ? "another one is better" : "it is no good any more");
		leaveCover(enemy);
	}
	if (!best)
		enemy.failed.clear(); // they may be good again later
	else if (!takeCover(person, enemy, *best, threat))
		enemy.failed.push_back(best);
}

// 0x78C7C0, 0x79BF70
void attack(const Instance& person, Instance *player, bool target, Enemy& enemy, VectorArg from, VectorArg feet, VectorArg eyes, float seconds) {
	const auto *settings = enemy.weapon ? getDtp<dtp::WeaponSettings>(enemy.weapon->settings) : nullptr;
	if (!settings)
		return;
	const Vector to = feet + -person.position;
	const float aside = std::remainder(PathFollower::YawTo(to, person.rotation.z) - person.rotation.z, 2.f * pi);
	const bool may = target && enemy.mind.state == AiState::Hostile && enemy.sees && enemy.isFree && !GAME_IsPlayerLocked() &&
		to.x * to.x + to.y * to.y + to.z * to.z <= settings->rangePeople * settings->rangePeople &&
		std::fabs(aside) <= aimTolerance && !(enemy.hides && enemy.fight.Now() == CoverFight::Step::Hidden) &&
		person.animComponentV2->Crouched() <= 0.f && MOVEMENT_IsFree(&person) && !MOVEMENT_IsBusy(&person);
	const uint32_t shots = enemy.fire.Update(*settings, burstRow, may, enemy.weapon->reloadSeconds, seconds, random01);
	for (uint32_t i = 0; i < shots; i++)
		shoot(person, *player, *settings, from, feet, eyes);
	if (shots)
		playShot(enemy, from);
	if (!enemy.fire.IsFiring())
		silence(enemy, SoundTypes::k4);
}

}

void ENEMY_Pause() {
	for (auto& [id, enemy] : enemies)
		silence(enemy, SoundTypes::k6);
}

void ENEMY_Notice(int32_t person) { noticed.insert(person); }

void ENEMY_HearShot(float radius) {
	shotNoise = std::max(shotNoise, radius);
}

void ENEMY_Disturb(const Disturbance& disturbance) { disturbances.push_back(disturbance); }
void ENEMY_KeepDisturbing(const Disturbance& disturbance) { lasting[disturbance.object] = {disturbance, {}}; }
void ENEMY_EndDisturbing(uint32_t object) { lasting.erase(object); }

AiState ENEMY_State(int32_t person) {
	const auto it = enemies.find(person);
	return it == enemies.end() ? AiState::Calm : it->second.mind.state;
}

void ENEMY_Update(Instance *player, VectorArg feet, VectorArg eyes, float speed, float seconds) {
	static uint32_t frame = 0;
	if (seconds <= 0.f)
		return;
	frame++;
	const float shot = std::exchange(shotNoise, 0.f);
	const std::vector<Disturbance> news = std::exchange(disturbances, {});
	const float steps = player && player->object && player->object->character ? player->object->character->steps.Radius(speed) : 0.f;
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
		if (isNew) {
			enemy.weapon = weaponOf(*person);
			fprintf(stderr, "Enemy %x: looks for the player, has %s\n", person->introUniqueID, enemy.weapon ? enemy.weapon->name : "no weapon that works");
		}
		const Matrix& eye = anim->matrices[sight.eyeBone];
		const Vector from {eye.m[3][0], eye.m[3][1], eye.m[3][2], 0.f}; // TODO: retail shoots from the weapon
		if (const float now = health ? health->Total() : 0.f; now != enemy.health) { // only the player shoots at them here
			if (!isNew && target && now < enemy.health && enemy.mind.Attacked(feet)) {
				fprintf(stderr, "Enemy %x: was hit, hostile\n", person->introUniqueID);
				act(*person, enemy.mind, true);
			}
			enemy.health = now;
		}
		if (noticed.erase(person->introUniqueID) && target && enemy.mind.Attacked(feet)) {
			fprintf(stderr, "Enemy %x: was told about the player, hostile\n", person->introUniqueID);
			act(*person, enemy.mind, true);
		}
		auto hear = [&](float radius, const char *what) {
			if (!target || enemy.mind.state == AiState::Hostile || !hears(*person, feet, radius) || !enemy.mind.Heard(feet))
				return;
			fprintf(stderr, "Enemy %x: heard %s, suspicious\n", person->introUniqueID, what);
			act(*person, enemy.mind, true);
		};
		hear(shot, "a shot");
		auto disturb = [&](const Disturbance& what) {
			if (enemy.mind.state == AiState::Hostile || !notices(*person, what, *settings, eye, enemy.mind.Shape(sight)))
				return false;
			if (enemy.mind.Heard(what.at)) {
				fprintf(stderr, "Enemy %x: %s object %x (kind %u), suspicious\n", person->introUniqueID, what.isSeen ? "saw" : "heard", what.object, what.kind);
				act(*person, enemy.mind, true);
			}
			return true;
		};
		for (const Disturbance& what : news)
			disturb(what);
		if (!enemy.mind.Wait(seconds)) {
			useCover(*person, player, target, enemy, *settings, eyes + -feet, false, seconds);
			person->animComponentV2->Crouch(isDown(enemy) ? enemy.crouches : 0);
			attack(*person, player, target, enemy, from, feet, eyes, seconds);
			continue;
		}
		const Vector to = feet + -person->position;
		const bool seen = target && sees(*person, *player, eye, enemy.mind.Shape(sight), feet, eyes);
		const float distance = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
		const bool changed = enemy.mind.Look(seen, feet, distance, *settings);
		if (changed)
			fprintf(stderr, "Enemy %x: %s, %.1f m away\n", person->introUniqueID, AiStateName(enemy.mind.state), distance / walkMetre);
		if (changed || !isDown(enemy))
			act(*person, enemy.mind, changed);
		if (!seen)
			hear(steps, "steps");
		for (auto& [object, one] : lasting)
			if (!one.noticed.count(person->introUniqueID) && disturb(one.what))
				one.noticed.insert(person->introUniqueID);
		useCover(*person, player, target, enemy, *settings, eyes + -feet, true, seconds);
		person->animComponentV2->Crouch(isDown(enemy) ? enemy.crouches : 0);
		enemy.sees = seen;
		enemy.isFree = seen && !isFriendBetween(*person, *player, from, feet + (eyes + -feet) * 0.75f);
		attack(*person, player, target, enemy, from, feet, eyes, seconds);
	}
	noticed.clear();
	for (auto it = enemies.begin(); it != enemies.end();) {
		if (it->second.met == frame) {
			++it;
			continue;
		}
		silence(it->second, SoundTypes::k4); // dead, or gone with the level
		it = enemies.erase(it);
	}
}
