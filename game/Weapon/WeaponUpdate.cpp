#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <utility>
#include "BulletMarks.h"
#include "CameraShakes.h"
#include "HitParticles.h"
#include "MuzzleFlash.h"
#include "WeaponKinds.h"
#include "WeaponModel.h"
#include "WeaponUpdate.h"
#include "cdc/dtp/soundplex.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileSystem.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/DTPTypes.h"
#include "cdcResource/ResolveObject.h"
#include "cdcSound/SoundPlex.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "game/AI/EnemyUpdate.h"
#include "cdcObjects/UberObject.h"
#include "game/Actor/HealthUpdate.h"
#include "game/DX3Player.h"
#include "game/dtp/camerashake.h"
#include "game/dtp/hiteffect.h"
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/dtp/objecttypes/globalloading.h"
#include "game/dtp/weaponsettings.h"

using namespace cdc;

extern GlobalDatabase *globalDatabase;
extern char pathPrefix[36];

namespace {

// Where a bullet hits. TODO: retail gets the object from the weapon
constexpr const char *hitObject = "fx_bullet_hit_master";
constexpr uint32_t hitSound = 88042, hitEffects = 88064, hitParticles = 88046; // spg_material.snd, .datfxi and .datdfx
constexpr uint32_t fleshSurface = 17;
constexpr float dryFireSecond = 7 / 30.f; // when the trigger comes back, frame 7 of wpn_dryfire

float reloadTime = 0.f; // since it began
float dryFireLeft = 0.f; // until the second sound
uint32_t requestedHits = 0;
std::map<const WeaponKind*, uint32_t> requestedObjects; // they stay loaded
const WeaponKind *shownKind = nullptr; // whose movement and sounds the rest belongs to
WeaponMotion motion;
WeaponMotion::Kind lastMotion = WeaponMotion::Hidden;
float lastMotionSeconds = 0.f;
ArmsMovement movement;
EyeMovement eyeMovement;
float sinceShot = 1000.f;
uint32_t shots = 0;
float motionClock = 0.f;
bool isShown = false; // the model, in the last picture
CameraShakes shakes;
BulletMarks marks;
HitParticles particles;
const GlobalLoading *globalLoading = nullptr;

const Object *objectOf(const WeaponKind& kind) { // null until it is loaded
	const auto it = requestedObjects.find(&kind);
	const ObjectTracker *tracker = it != requestedObjects.end() && it->second ? getByObjectListIndex(it->second) : nullptr;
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

// What is heard while the trigger of an automatic weapon is held
SoundHandle fireSound;
std::map<const WeaponKind*, bool> requestedSounds;

void loadFireSound(const WeaponKind& kind) {
	if (!kind.fireArchive || std::exchange(requestedSounds[&kind], true))
		return;
	const std::string path = std::string(pathPrefix) + kind.fireArchive;
	if (getDefaultFileSystem()->FileExists(path.c_str())) // stays loaded
		ResolveObject::create(path.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, FileRequest::NORMAL);
	else
		fprintf(stderr, "Weapon: %s is missing, so shots are not heard\n", path.c_str());
}

bool isFireHeard() { return fireSound.isSet() && *fireSound; }

void endFireSound(SoundTypes::EndType type) {
	if (isFireHeard())
		fireSound->End(type);
	fireSound = SoundHandle(); // its end is heard without it, also when the next shots begin
}

// Draws and holsters are heard where their animations say
void playMotionCues(const WeaponKind& kind) {
	const WeaponMotion::Kind now = motion.Now();
	const float seconds = motion.Seconds(), before = now == lastMotion && seconds >= lastMotionSeconds ? lastMotionSeconds : -1.f;
	lastMotion = now, lastMotionSeconds = seconds;
	if (now != WeaponMotion::Draw && now != WeaponMotion::Holster)
		return;
	const WeaponCue& cue = now == WeaponMotion::Draw ? kind.drawCue : kind.holsterCue;
	if (cue.sound && before < cue.at && cue.at <= seconds)
		play(cue.sound);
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
	using Part = dtp::HitEffect::Part;
	for (const Part *part = effect ? effect->parts : nullptr; part && part->bits != Part::end; part = part->Next())
		if (part->IsOn() && part->What() == Part::Effect && part->Type() == dtp::HitEffect::Particles && uint16_t(part->Half(1)) < kinds->numKinds)
			particles.Start(kinds->kinds[uint16_t(part->Half(1))], at, normal, random01);
}

void requestHits() {
	if (!requestedHits && (requestedHits = objectIdByName(hitObject)))
		requestObjectNormal(requestedHits);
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
		Instance *target = hit.instance ? Instance::Find(hit.instance) : nullptr;
		HealthSystem *health = HEALTH_Of(target);
		WEAPON_ShowHit(settings, hit, at, health);
		if (!health) {
			fprintf(stderr, "Weapon: shot hits %s %x after %.1f m, surface %d\n", target ? "object" : "the level", hit.instance, metres, int(surface));
			if (target)
				UBEROBJECT_Hurt(hit.instance, settings.damage, settings.damageType, true);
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

void WEAPON_ShowHit(const dtp::WeaponSettings& settings, const CollisionHit& hit, VectorArg at, bool isPerson) {
	requestHits();
	const uint32_t surface = hit.face ? hit.face->surface : 0;
	if (const auto *mark = hit.instance ? nullptr : BulletMarks::Find(settings.marks, settings.numMarks, surface))
		marks.Add(*mark, at, hit.normal, random01(), random01());
	showHit(isPerson ? fleshSurface : surface, at, hit.normal);
}

static WeaponPicture pictureOf(const Object *object, const DX3Player& player) {
	return {*shownKind, object, motion.Now(), motion.Seconds(), motionClock, !player.weapon.Loaded(), movement, sinceShot, shots};
}

// After what the weapon does in this frame
static void updateMovement(const WeaponView& view, float seconds) {
	const Object *object = motion.Now() != WeaponMotion::Hidden && shownKind ? objectOf(*shownKind) : nullptr;
	const DX3Player *player = getPlayer();
	if (object && player) {
		movement.Update(WEAPON_GetMovementLengths(object), view.moves, motion.Now() != WeaponMotion::Idle, seconds);
		eyeMovement.Update(WEAPON_GetEyes(pictureOf(object, *player)), 2 + motion.Now(), seconds);
	} else {
		movement.Update(WEAPON_GetUnarmedLengths(), view.moves, false, seconds);
		eyeMovement.Update(WEAPON_GetUnarmedEyes(movement, view.moves.crouched), view.moves.crouched, seconds);
	}
}

void WEAPON_Initialize(const GlobalLoading& loading) { globalLoading = &loading; }

void WEAPON_Update(float seconds, const WeaponView& view, const WeaponKeys& keys) {
	shakes.Update(seconds);
	particles.Update(seconds, random01);
	DX3Player *player = getPlayer();
	if (!player || !player->instance)
		return;
	const WeaponKind *kind = player->CarriedWeapon();
	Weapon& weapon = player->weapon;
	const auto *settings = kind ? getDtp<dtp::WeaponSettings>(kind->settings) : nullptr;
	if (!settings || (player->health.IsSetUp() && player->health.IsDead())) {
		weapon.Holster();
		motion.Hide();
		endFireSound(SoundTypes::k6);
		updateMovement(view, seconds);
		return;
	}
	if (kind != shownKind) {
		shownKind = kind;
		motion.Hide();
		endFireSound(SoundTypes::k6);
		dryFireLeft = 0.f;
	}
	if (uint32_t& object = requestedObjects[kind]; !object && (object = objectIdByName(kind->object)))
		requestObjectNormal(object);
	loadFireSound(*kind);
	requestHits();
	FLASH_Request();
	if (!weapon.IsLoaded())
		weapon.Load(settings->magazine);

	if (dryFireLeft > 0.f && (dryFireLeft -= seconds) <= 0.f)
		play(kind->dryFireSounds[1]);
	const bool endless = player->endlessAmmunition; // 0x750C10, 0x750CB0
	const auto reserve = [&] { return endless ? settings->magazine : uint32_t(std::max(player->pickups.Count(kind->ammo), 0)); };
	if (weapon.IsReloading()) {
		for (const WeaponCue& cue : kind->reloadCues)
			if (reloadTime <= cue.at && cue.at < reloadTime + seconds)
				play(cue.sound);
		reloadTime += seconds;
	}
	if (const uint32_t rounds = weapon.Update(*settings, reserve(), seconds)) {
		if (!endless)
			player->pickups.Remove(kind->ammo, int32_t(rounds));
		fprintf(stderr, "Weapon: reloaded, %u rounds and %u left\n", weapon.Loaded(), reserve());
	}

	if (keys.holster) {
		if (weapon.drawn)
			weapon.Holster();
		else
			weapon.drawn = true;
	}
	bool fired = false;
	if (keys.fire || (kind->isAutomatic && keys.fireHeld))
		switch (weapon.Trigger(*settings)) {
		case Weapon::Fired:
			fired = true;
			if (!kind->isAutomatic)
				play(kind->fireSound);
			else if (auto *sound = static_cast<dtp::SoundPlex*>(DTPDataSection::getPointer(kind->fireSound)); sound && !isFireHeard())
				fireSound = SOUND_StartPaused(sound, 0.f);
			shoot(*settings, weapon, view, player->instance);
			ENEMY_HearShot(settings->noise);
			if (const auto *shake = getDtp<dtp::CameraShake>(kind->shake))
				shakes.Start(*shake);
			break;
		case Weapon::Empty:
			if (keys.fire && !reserve()) {
				play(kind->dryFireSounds[0]);
				dryFireLeft = dryFireSecond;
				fprintf(stderr, "Weapon: empty\n");
			}
			break;
		default:
			break;
		}
	if ((keys.reload || (settings->flags & 1 && !weapon.Loaded())) && weapon.Reload(*settings, reserve(), kind->reloadSeconds))
		reloadTime = 0.f;
	// Not in the frame of the last shot, whose sound may begin a moment later
	if (!fired && !(keys.fireHeld && weapon.drawn && weapon.Loaded() && !weapon.IsReloading()))
		endFireSound(SoundTypes::k4);

	sinceShot = fired ? 0.f : sinceShot + seconds;
	shots += fired;
	motionClock = std::fmod(motionClock + seconds, 3600.f);
	const Object *object = objectOf(*kind);
	if (WeaponMotion::Lengths lengths; !WEAPON_GetMotionLengths(object, lengths))
		motion.Hide();
	else if (motion.Update(lengths, weapon.drawn, fired, weapon.IsReloading(), seconds))
		weapon.Wait(lengths.draw);
	playMotionCues(*kind);
	updateMovement(view, seconds);
}

void WEAPON_Pause() { endFireSound(SoundTypes::k6); }

void WEAPON_Draw(const Matrix& view, const Vector& eyes, bool withArms) {
	DX3Player *player = getPlayer();
	isShown = false;
	bool complete = !globalLoading || MARKS_Draw(marks, *globalLoading, eyes);
	complete = PARTICLES_Draw(particles, view, eyes) && complete;
	if (const Object *object = shownKind ? objectOf(*shownKind) : nullptr; withArms && object && player && player->instance)
		isShown = WEAPON_DrawModel(pictureOf(object, *player), view, eyes) && complete;
}

void WEAPON_MoveEyes(Matrix& view, Vector& eyes) { EYES_Move(eyeMovement.Now(), view, eyes); }

void WEAPON_Shake(const dtp::CameraShake& shake) { shakes.Start(shake); }

void WEAPON_ShakeCamera(Matrix& view, Vector& eyes) {
	const auto axis = [&](int i, float sign) { return Vector {view.m[0][i] * sign, view.m[1][i] * sign, view.m[2][i] * sign, 0.f}; };
	CameraShakes::Camera camera {axis(0, 1.f), axis(1, -1.f), axis(2, 1.f), eyes}; // the matrix has y up
	shakes.Move(camera);
	eyes = camera.eyes;
	const auto put = [&](int i, const Vector& v, float sign) {
		view.m[0][i] = v.x * sign, view.m[1][i] = v.y * sign, view.m[2][i] = v.z * sign;
		view.m[3][i] = -sign * (v.x * eyes.x + v.y * eyes.y + v.z * eyes.z);
	};
	put(0, camera.right, 1.f), put(1, camera.down, -1.f), put(2, camera.forward, 1.f);
}

void WEAPON_LeaveLevel() {
	shakes.Clear();
	marks.Clear();
	particles.Clear();
	motion.Hide();
	endFireSound(SoundTypes::k6);
	movement.Reset();
	eyeMovement.Reset();
	sinceShot = 1000.f;
	WEAPON_ReleaseModel();
}

void WEAPON_GivePistol() {
	DX3Player *player = getPlayer();
	if (!player)
		return;
	if (player->CarriedWeapon()) { // but it may be put away
		player->weapon.drawn = true;
		return;
	}
	const WeaponKind& pistol = weaponKinds[0];
	player->pickups.Add(pistol.pickup, 1);
	player->pickups.Add(pistol.ammo, 40);
	player->weaponPickup = pistol.pickup;
	player->weapon = {};
	player->weapon.drawn = true;
	fprintf(stderr, "Weapon: the level was loaded directly, so the player gets a pistol\n");
}

bool WEAPON_GetHud(WeaponHud& hud) {
	DX3Player *player = getPlayer();
	const WeaponKind *kind = player ? player->CarriedWeapon() : nullptr;
	const auto *settings = kind ? getDtp<dtp::WeaponSettings>(kind->settings) : nullptr;
	if (!settings || !player->weapon.drawn || !player->weapon.IsLoaded())
		return false;
	const Weapon& weapon = player->weapon;
	hud = {weapon.Loaded(), uint32_t(std::max(player->pickups.Count(kind->ammo), 0)), weapon.IsReloading(), weapon.Spread(*settings), isShown, player->endlessAmmunition};
	return true;
}
