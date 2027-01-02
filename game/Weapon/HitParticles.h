#pragma once
#include <cstdint>
#include <functional>
#include <vector>
#include "cdcMath/Math.h"

namespace dtp { struct HitEffects; struct ParticleKind; }

// Smoke, sparks and splinters where bullets hit, and those of objects. Follows 0x597520 and 0x5933F0, see docs/WEAPONS.md
class HitParticles {
public:
	static constexpr size_t most = 1024, mostEmitters = 64; // then new ones are left out

	explicit HitParticles(size_t particleLimit = most, size_t emitterLimit = mostEmitters)
		: particleLimit(particleLimit), emitterLimit(emitterLimit) {}

	struct Look {
		float width, height; // height along the path
		float color[4]; // red, green, blue, alpha. 1 is normal
	};
	struct Particle {
		const dtp::ParticleKind *kind;
		cdc::Vector position, velocity; // per frame of 1/30 s
		cdc::Vector right, up; // of the wall, or of what they were turned with
		float age, life; // frames
		float angle, spin; // radians
		float sizeRandom[3]; // of the first three sizes
		uint8_t tile;
		uint32_t owner; // what it moves along with, or 0. Then these two are in its axes
		int16_t marker;
		cdc::Vector ownPosition, ownVelocity;

		Look Now() const;
	};

	using Random = std::function<float()>; // from 0 to 1
	// Where a marker of an object is now, see ParticleKind::Marker. False if the object is gone
	using Places = std::function<bool(uint32_t owner, int16_t marker, cdc::Matrix& place)>;

	// What a surface gets, an id, or 0
	static uint32_t Find(const dtp::HitEffects& effects, uint32_t surface);
	void Start(const dtp::ParticleKind& kind, const cdc::Vector& at, const cdc::Vector& normal, const Random& random);
	// At an object, whose id is not 0. They come from the marker, or from that of the kind if it is 0
	void Start(const dtp::ParticleKind& kind, uint32_t owner, int16_t marker, const Random& random, const Places& places);
	void EndEmitters(uint32_t owner, int16_t id); // -1 for all. What is in the air stays. 0x57FFF0
	void RemoveOwner(uint32_t owner); // when an instance is removed
	void RemoveGroup(uint8_t group); // of any object. 0x5904F0
	void Update(float seconds, const Random& random, const Places& places = {});
	void Forget(const dtp::ParticleKind *first, size_t count); // before they are unloaded
	void Clear() { particles.clear(), emitters.clear(); }
	const std::vector<Particle>& All() const { return particles; }

private:
	struct Axes { cdc::Vector x, y, z; };
	struct Origin {
		cdc::Vector at;
		Axes place, speed;
		cdc::Matrix attached; // only if there is an owner
	};
	struct Emitter { // goes on for some time
		const dtp::ParticleKind *kind;
		uint32_t owner; // or 0
		int16_t marker;
		Origin origin; // only without an owner, whose place is looked up
		bool isEndless;
		float left, due; // frames, particles
	};
	static bool Find(const Emitter& emitter, const Places& places, Origin& origin);
	void Begin(Emitter emitter, const Random& random, const Places& places);
	void Emit(const Emitter& from, const Origin& origin, const Random& random);

	size_t particleLimit, emitterLimit;
	std::vector<Particle> particles;
	std::vector<Emitter> emitters;
};

// Shows them, while a scene is recorded. False if a material is missing. In HitParticlesDraw.cpp
bool PARTICLES_Draw(const HitParticles& particles, const cdc::Matrix& view, const cdc::Vector& eyes, bool batchByMaterial = false);
