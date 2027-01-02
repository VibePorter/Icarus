#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <set>
#include <vector>
#include "ObjectParticles.h"
#include "StartupEffects.h"
#include "cdcWorld/Object.h"
#include "cdcResource/DTPTypes.h"
#include "cdcMath/MatrixInlines.h"
#include "cdcWorld/GameTracker.h"
#include "cdcWorld/Instance.h"
#include "game/DeferredRenderingObject.h"
#include "game/EffectLightModel.h"
#include "game/LightList.h"
#include "game/Weapon/HitParticles.h"
#include "game/dtp/hiteffect.h"
#include "game/script/game/Anchor.h"

using namespace cdc;

namespace {

struct File { const dtp::ParticleKind *kinds; uint32_t count; };
struct StartupEffect { uint32_t owner, file; float frame; };
std::vector<StartupEffect> startupEffects;
HitParticles particles;
HitParticles sceneryParticles(8192, 2048);
bool reportedScenery = false;
LightList lights;
EffectLightModel lightModels[LightList::most];
std::map<uint32_t, File> files; // those in use, by id
std::set<std::pair<uint32_t, uint32_t>> missingMaterials;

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

void drawLights() { // as DeferredRenderingObject::Drawable::draw has it
	size_t next = 0;
	for (const auto& one : lights.All()) {
		const auto *light = getDtp<EffectLight>(one.data);
		Matrix at;
		if (!light || !place(one.owner, light->Marker(), at))
			continue;
		const float age = gameTrackerX.Milliseconds() - one.start;
		const auto& own = light->animations;
		LightColor color;
		if (const auto *colors = own.colors ? getDtp<dtp::LightColors>(own.colors) : nullptr)
			color = LIGHT_Color(*colors, own.color, age);
		if (color.IsDark())
			continue;
		if (const auto *rotations = own.rotations ? getDtp<dtp::LightRotations>(own.rotations) : nullptr)
			at = at * LIGHT_Matrix(LIGHT_Rotation(*rotations, own.rotation, age));
		lightModels[next++].Draw(*light, at, &color); // its shape may still be loading
	}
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
		sceneryParticles.Forget(it->second.kinds, it->second.count);
		it = files.erase(it);
	}
}

}

void OBJECTPARTICLES_StartInstance(const Instance& instance) {
	const auto& object = *instance.object;
	const auto address = reinterpret_cast<uintptr_t>(object.punsigned4);
	if (!address || address % alignof(uint16_t))
		return;
#ifdef ICARUS_NATIVE_RESOURCES
	const size_t bytes = object.startupEventBytes;
#else
	const auto events = DTPDataSection::getId(address);
	const size_t bytes = DTPDataSection::getPointer(events) == object.punsigned4
		? DTPDataSection::getSize(events) : 0;
#endif
	VisitStartupEffects(object.punsigned4, bytes, [&](uint32_t reference) {
		const uint32_t id = DTPDataSection::getId(reference);
		startupEffects.push_back({uint32_t(instance.introUniqueID), id, 0.f});
	});
}

void OBJECTPARTICLES_RemoveInstance(uint32_t instance) {
	std::erase_if(startupEffects, [=](const auto& effect) { return effect.owner == instance; });
	particles.RemoveOwner(instance);
	sceneryParticles.RemoveOwner(instance);
}

static void startParticles(HitParticles& pool, uint32_t instance, uint32_t file, uint32_t index, int16_t marker) {
	const auto *kinds = getDtp<dtp::ParticleKinds>(file);
	if (!kinds || index >= kinds->numKinds) {
		fprintf(stderr, "Effect: particles %x of file %x are not loaded\n", index, file);
		return;
	}
	files[file] = {kinds->kinds, kinds->numKinds};
	const auto& kind = kinds->kinds[index];
	if (!kind.material && missingMaterials.emplace(file, index).second)
		fprintf(stderr, "Effect: particle kind %u in file %x has no material\n", index, file);
	pool.Start(kind, instance, marker, random01, place);
}

void OBJECTPARTICLES_Start(uint32_t instance, uint32_t file, uint32_t index, int16_t marker) {
	forgetUnloaded();
	startParticles(particles, instance, file, index, marker);
}

void OBJECTPARTICLES_EndEmitters(uint32_t instance, int16_t id) {
	forgetUnloaded();
	particles.EndEmitters(instance, id);
	sceneryParticles.EndEmitters(instance, id);
}

void OBJECTPARTICLES_RemoveGroup(uint8_t group) {
	forgetUnloaded();
	particles.RemoveGroup(group);
	sceneryParticles.RemoveGroup(group); // of any object, whatever started them
}

void OBJECTPARTICLES_StartLight(uint32_t instance, uint32_t data, float seconds) {
	const auto *light = getDtp<EffectLight>(data);
	if (!light) {
		fprintf(stderr, "Effect: light %x is not loaded\n", data);
		return;
	}
	EffectLightModel::Request(light->shape);
	lights.Start(instance, data, seconds, gameTrackerX.Milliseconds());
}

void OBJECTPARTICLES_Update(float seconds) {
	lights.Update(gameTrackerX.Milliseconds(), [](uint32_t owner) { return !Instance::Find(owner); });
	forgetUnloaded();
	std::erase_if(startupEffects, [&](StartupEffect& running) {
		const auto *effect = getDtp<dtp::HitEffect>(running.file);
		if (!effect) {
			fprintf(stderr, "Effect: startup effect %x on instance %x is not loaded\n", running.file, running.owner);
			return true;
		}
		const float from = running.frame;
		running.frame += seconds * 30.f;
		return !effect->Play(from, running.frame, [&](const dtp::HitEffect::Part& part) {
			if (part.What() == dtp::HitEffect::Part::Effect && part.Type() == dtp::HitEffect::Particles)
				startParticles(sceneryParticles, running.owner, DTPDataSection::getId(effect->file), uint16_t(part.Half(1)), part.Half(2));
		});
	});
	particles.Update(seconds, random01, place);
	sceneryParticles.Update(seconds, random01, place);
}

void OBJECTPARTICLES_Draw(const Matrix& view, const Vector& eyes) {
	forgetUnloaded();
	drawLights();
	PARTICLES_Draw(particles, view, eyes);
	PARTICLES_Draw(sceneryParticles, view, eyes, true);
	if (!reportedScenery && !sceneryParticles.All().empty() && std::getenv("ICARUS_SCENE_SMOKE")) {
		reportedScenery = true;
		fprintf(stderr, "Scene smoke: scenery particle draw reached with %zu live particles\n",
		        sceneryParticles.All().size());
	}
}

void OBJECTPARTICLES_LeaveLevel() {
	startupEffects.clear();
	particles.Clear();
	sceneryParticles.Clear();
	reportedScenery = false;
	files.clear();
	missingMaterials.clear();
	lights.Clear();
	for (auto& model : lightModels)
		model.Release();
}
