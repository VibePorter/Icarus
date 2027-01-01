#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include "BulletMarks.h"
#include "CameraShakes.h"
#include "HitParticles.h"
#include "MuzzleFlash.h"
#include "WeaponModel.h"
#include "WeaponUpdate.h"
#include "cdc/dtp/soundplex.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/DTPTypes.h"
#include "cdcSound/SoundPlex.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "game/Actor/HealthUpdate.h"
#include "game/DX3Player.h"
#include "game/dtp/camerashake.h"
#include "game/dtp/hiteffect.h"
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/dtp/objecttypes/globalloading.h"
#include "game/dtp/weaponsettings.h"

using namespace cdc;

extern GlobalDatabase *globalDatabase;

namespace {

// The pistol. Ids of data, from the installed files. TODO: retail finds all of them through the item:
// the pickup names the ammunition at 40, the object in the hands (weapon_pistol_equip) the settings, and its
// animations the sounds.
constexpr uint32_t pistolPickup = 1531, pistolAmmo = 1532, pistolSettings = 7811;
constexpr const char *pistolObject = "weapon_pistol_equip"; // brings the sounds
constexpr uint32_t fireSound = 7621, dryFireSounds[] = {7627, 7628};
constexpr uint32_t fireShake = 7643; // wfx_smallarm_light.camshake
// Where a bullet hits. TODO: retail gets the object from the weapon
constexpr const char *hitObject = "fx_bullet_hit_master";
constexpr uint32_t hitSound = 88042, hitEffects = 88064, hitParticles = 88046; // spg_material.snd, .datfxi and .datdfx
constexpr uint32_t fleshSurface = 17;
constexpr float dryFireSecond = 7 / 30.f; // when the trigger comes back, frame 7 of wpn_dryfire

// wpn_reload of the pistol: 27 keys of 200 ticks, 3000 ticks are a second. Its effects are placed by frame.
constexpr float reloadSeconds = 27 * 200 / 3000.f;
struct Cue { uint32_t sound; float at; };
constexpr Cue reloadCues[] = {{7617, 6 / 30.f}, {7616, 24 / 30.f}, {7612, 28 / 30.f}, {7619, 35 / 30.f}}; // out, in, clip in, slide

float reloadTime = 0.f; // since it began
float dryFireLeft = 0.f; // until the second sound
uint32_t requestedObject = 0, requestedHits = 0;
WeaponMotion motion;
ArmsMovement movement;
float sinceShot = 1000.f;
uint32_t shots = 0;
float motionClock = 0.f;
bool isShown = false; // the model, in the last picture
CameraShakes shakes;
BulletMarks marks;
HitParticles particles;
const GlobalLoading *globalLoading = nullptr;

const Object *objectInHands() { // null until it is loaded
	const ObjectTracker *tracker = requestedObject ? getByObjectListIndex(requestedObject) : nullptr;
	return tracker ? tracker->objBlob : nullptr;
}

DX3Player *getPlayer() { return PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr; }

float random01() {
	static std::minstd_rand generator{std::random_device{}()};
	return std::uniform_real_distribution<float>(0.f, 1.f)(generator);
}

void play(uint32_t id) {
	auto *sound = static_cast<dtp::SoundPlex*>(DTPDataSection::getPointer(id));
	if (sound) // not loaded yet, or missing
		SOUND_StartPaused(sound, 0.f);
}

// The sound, the smoke and so on, by the surface
void showHit(uint32_t surface, const Vector& at, const Vector& normal) {
	const auto *choice = static_cast<dtp::SoundPlex*>(DTPDataSection::getPointer(hitSound));
	if (choice && choice->m_type == dtp::SoundPlex::SoundPlexSelector_Selector && choice->m_data) {
		const uint32_t id = static_cast<dtp::SoundPlex::Selector*>(choice->m_data)->Find(uint16_t(surface));
		auto *sound = static_cast<dtp::SoundPlex*>(DTPDataSection::getPointer(id)); // comes with the level
		if (!sound)
			fprintf(stderr, "Weapon: the level has no sound %u for surface %u\n", id, surface);
		else if (SoundHandle handle = SOUND_StartPaused(sound, 0.f); handle.isSet() && *handle) {
			handle->SetPosition(at);
			handle->controls3d.playbackType = 0x101; // 3D
		}
	}
	const auto *effects = getDtp<dtp::HitEffects>(hitEffects);
	const auto *kinds = getDtp<dtp::ParticleKinds>(hitParticles);
	const uint32_t id = effects && kinds ? HitParticles::Find(*effects, surface) : 0;
	const auto *effect = id ? getDtp<dtp::HitEffect>(id) : nullptr;
	for (const auto *part = effect ? effect->parts : nullptr; part && part->bits != dtp::HitEffects::end; part++)
		if (part->type == dtp::HitEffect::Particles && part->index < kinds->numKinds)
			particles.Start(kinds->kinds[part->index], at, normal, random01);
}

void shoot(const dtp::WeaponSettings& settings, const Weapon& weapon, const WeaponView& view, const Instance *self) {
	const uint32_t ignored[] = {uint32_t(self->introUniqueID)};
	const float spread = weapon.Spread(settings) * view.edge;
	for (uint32_t i = 0; i < std::clamp(settings.bullets, 1u, 32u); i++) {
		const float away = Weapon::SpreadOf(settings, spread, random01(), random01()), angle = random01() * 6.2831853f;
		const float x = away * std::cos(angle), y = away * std::sin(angle);
		const Vector& f = view.forward, &r = view.right, &u = view.up, &p = view.position;
		const Vector direction {f.x + r.x * x + u.x * y, f.y + r.y * x + u.y * y, f.z + r.z * x + u.z * y, 0.f};
		const float scale = settings.range / std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
		const Vector end {p.x + direction.x * scale, p.y + direction.y * scale, p.z + direction.z * scale, p.w};
		CollisionHit hit;
		if (!COLLISION_Line(p, end, {CollisionQuery::SIGHT, ignored, 1}, hit)) {
			fprintf(stderr, "Weapon: shot hits nothing\n");
			continue;
		}
		const float metres = hit.fraction * settings.range / 316.0556f;
		const Vector at {p.x + (end.x - p.x) * hit.fraction, p.y + (end.y - p.y) * hit.fraction, p.z + (end.z - p.z) * hit.fraction, p.w};
		const uint32_t surface = hit.face ? hit.face->surface : 0;
		if (const auto *mark = hit.instance ? nullptr : BulletMarks::Find(settings.marks, settings.numMarks, surface))
			marks.Add(*mark, at, hit.normal, random01(), random01());
		Instance *target = hit.instance ? Instance::Find(hit.instance) : nullptr;
		HealthSystem *health = HEALTH_Of(target);
		showHit(health ? fleshSurface : surface, at, hit.normal);
		if (!health) {
			fprintf(stderr, "Weapon: shot hits %s %x after %.1f m, surface %d\n", target ? "object" : "the level", hit.instance, metres, int(surface));
			continue;
		}
		const float factor = globalDatabase && target->object->character ?
			BODY_DamageFactor(target->object->character->body, *globalDatabase, hit.segment, settings.damageType) : 1.f;
		const float before = health->Total();
		HEALTH_Damage(target, settings.damage * factor, settings.damageType);
		fprintf(stderr, "Weapon: shot hits person %x after %.1f m, segment %d, damage %.1f x %.2f, health %.1f -> %.1f\n",
			hit.instance, metres, int(hit.segment), settings.damage, factor, before, health->Total());
	}
}

}

void WEAPON_Initialize(const GlobalLoading& loading) { globalLoading = &loading; }

void WEAPON_Update(float seconds, const WeaponView& view, const WeaponKeys& keys) {
	shakes.Update(seconds);
	particles.Update(seconds, random01);
	DX3Player *player = getPlayer();
	if (!player || !player->instance)
		return;
	Weapon& weapon = player->pistol;
	const auto *settings = getDtp<dtp::WeaponSettings>(pistolSettings);
	if (!settings || !player->pickups.Count(pistolPickup) || (player->health.IsSetUp() && player->health.IsDead())) {
		weapon.Holster();
		motion.Hide();
		return;
	}
	if (!requestedObject && (requestedObject = objectIdByName(pistolObject)))
		requestObjectNormal(requestedObject); // stays loaded
	if (!requestedHits && (requestedHits = objectIdByName(hitObject)))
		requestObjectNormal(requestedHits);
	FLASH_Request();
	if (!weapon.IsLoaded())
		weapon.Load(settings->magazine);

	if (dryFireLeft > 0.f && (dryFireLeft -= seconds) <= 0.f)
		play(dryFireSounds[1]);
	const bool endless = player->endlessAmmunition; // 0x750C10, 0x750CB0
	const auto reserve = [&] { return endless ? settings->magazine : uint32_t(std::max(player->pickups.Count(pistolAmmo), 0)); };
	if (weapon.IsReloading()) {
		for (const Cue& cue : reloadCues)
			if (reloadTime <= cue.at && cue.at < reloadTime + seconds)
				play(cue.sound);
		reloadTime += seconds;
	}
	if (const uint32_t rounds = weapon.Update(*settings, reserve(), seconds)) {
		if (!endless)
			player->pickups.Remove(pistolAmmo, int32_t(rounds));
		fprintf(stderr, "Weapon: reloaded, %u rounds and %u left\n", weapon.Loaded(), reserve());
	}

	if (keys.holster) {
		if (weapon.drawn)
			weapon.Holster();
		else
			weapon.drawn = true;
		play(weapon.drawn ? 7614 : 7615);
	}
	bool fired = false;
	if (keys.fire)
		switch (weapon.Trigger(*settings)) {
		case Weapon::Fired:
			fired = true;
			play(fireSound);
			shoot(*settings, weapon, view, player->instance);
			if (const auto *shake = getDtp<dtp::CameraShake>(fireShake))
				shakes.Start(*shake);
			break;
		case Weapon::Empty:
			if (!reserve()) {
				play(dryFireSounds[0]);
				dryFireLeft = dryFireSecond;
				fprintf(stderr, "Weapon: empty\n");
			}
			break;
		default:
			break;
		}
	if ((keys.reload || (settings->flags & 1 && !weapon.Loaded())) && weapon.Reload(*settings, reserve(), reloadSeconds))
		reloadTime = 0.f;

	sinceShot = fired ? 0.f : sinceShot + seconds;
	shots += fired;
	motionClock = std::fmod(motionClock + seconds, 3600.f);
	if (WeaponMotion::Lengths lengths; !WEAPON_GetMotionLengths(objectInHands(), lengths))
		motion.Hide();
	else if (motion.Update(lengths, weapon.drawn, fired, weapon.IsReloading(), seconds))
		weapon.Wait(lengths.draw);
	movement.Update(WEAPON_GetMovementLengths(objectInHands()), view.moves, motion.Now() != WeaponMotion::Idle, seconds);
}

void WEAPON_Draw(const Matrix& view, const Vector& eyes, bool withArms) {
	DX3Player *player = getPlayer();
	isShown = false;
	bool complete = !globalLoading || MARKS_Draw(marks, *globalLoading, eyes);
	complete = PARTICLES_Draw(particles, view, eyes) && complete;
	if (const Object *object = objectInHands(); withArms && object && player && player->instance)
		isShown = WEAPON_DrawModel({object, motion.Now(), motion.Seconds(), motionClock, !player->pistol.Loaded(), movement, sinceShot, shots}, view, eyes) && complete;
}

void WEAPON_ShakeCamera(Matrix& view, Vector& eyes) {
	const Vector offset = shakes.Offset(); // to the right, down and forward
	const float to[3] {offset.x, -offset.y, offset.z}; // the matrix has y up
	eyes.x += view.m[0][0] * to[0] + view.m[0][1] * to[1] + view.m[0][2] * to[2];
	eyes.y += view.m[1][0] * to[0] + view.m[1][1] * to[1] + view.m[1][2] * to[2];
	eyes.z += view.m[2][0] * to[0] + view.m[2][1] * to[1] + view.m[2][2] * to[2];
	for (int i = 0; i < 3; i++)
		view.m[3][i] -= to[i];
}

void WEAPON_LeaveLevel() {
	shakes.Clear();
	marks.Clear();
	particles.Clear();
	motion.Hide();
	movement.Reset();
	sinceShot = 1000.f;
	WEAPON_ReleaseModel();
}

void WEAPON_GivePistol() {
	DX3Player *player = getPlayer();
	if (!player || player->pickups.Count(pistolPickup))
		return;
	player->pickups.Add(pistolPickup, 1);
	player->pickups.Add(pistolAmmo, 40);
	player->pistol = {};
	player->pistol.drawn = true;
	fprintf(stderr, "Weapon: the level was loaded directly, so the player gets a pistol\n");
}

bool WEAPON_GetHud(WeaponHud& hud) {
	const DX3Player *player = getPlayer();
	const auto *settings = getDtp<dtp::WeaponSettings>(pistolSettings);
	if (!player || !settings || !player->pistol.drawn || !player->pistol.IsLoaded())
		return false;
	const Weapon& weapon = player->pistol;
	hud = {weapon.Loaded(), uint32_t(std::max(player->pickups.Count(pistolAmmo), 0)), weapon.IsReloading(), weapon.Spread(*settings), isShown, player->endlessAmmunition};
	return true;
}
