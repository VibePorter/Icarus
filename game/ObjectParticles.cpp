#include <cstdio>
#include <map>
#include <random>
#include <set>
#include "ObjectParticles.h"
#include "cdcResource/DTPTypes.h"
#include "cdcWorld/Instance.h"
#include "game/Weapon/HitParticles.h"
#include "game/dtp/hiteffect.h"
#include "game/script/game/Anchor.h"

using namespace cdc;

namespace {

struct File { const dtp::ParticleKind *kinds; uint32_t count; };
HitParticles particles;
std::map<uint32_t, File> files; // those in use, by id

float random01() {
	static std::minstd_rand generator{std::random_device{}()};
	return std::uniform_real_distribution<float>(0.f, 1.f)(generator);
}

bool place(uint32_t owner, int16_t marker, Matrix& result) {
	Instance *instance = Instance::Find(owner);
	if (!instance)
		return false;
	const Anchor anchor = Anchor::Of(instance, marker);
	const Vector3 at = anchor.GetPosition();
	result = anchor.GetRotation();
	result.m[3][0] = at.x, result.m[3][1] = at.y, result.m[3][2] = at.z, result.m[3][3] = 1.f;
	return true;
}

// Levels are unloaded while others stay, and the kinds go with them
void forgetUnloaded() {
	for (auto it = files.begin(); it != files.end();) {
		const auto *now = getDtp<dtp::ParticleKinds>(it->first);
		if (now && now->kinds == it->second.kinds) {
			++it;
			continue;
		}
		particles.Forget(it->second.kinds, it->second.count);
		it = files.erase(it);
	}
}

}

void OBJECTPARTICLES_Start(uint32_t instance, uint32_t file, uint32_t index, int16_t marker) {
	forgetUnloaded();
	const auto *kinds = getDtp<dtp::ParticleKinds>(file);
	if (!kinds || index >= kinds->numKinds) {
		fprintf(stderr, "Effect: particles %x of file %x are not loaded\n", index, file);
		return;
	}
	files[file] = {kinds->kinds, kinds->numKinds};
	particles.Start(kinds->kinds[index], instance, marker, random01, place);
}

void OBJECTPARTICLES_EndEmitters(uint32_t instance, int16_t id) {
	forgetUnloaded();
	particles.EndEmitters(instance, id);
}

void OBJECTPARTICLES_RemoveGroup(uint8_t group) {
	forgetUnloaded();
	particles.RemoveGroup(group);
}

void OBJECTPARTICLES_Update(float seconds) {
	forgetUnloaded();
	particles.Update(seconds, random01, place);
}

void OBJECTPARTICLES_Draw(const Matrix& view, const Vector& eyes) {
	forgetUnloaded();
	static bool reported = false;
	if (!PARTICLES_Draw(particles, view, eyes) && !reported) {
		reported = true;
		fprintf(stderr, "Effect: the material of some particles is missing\n");
	}
}

void OBJECTPARTICLES_LeaveLevel() {
	particles.Clear();
	files.clear();
}
