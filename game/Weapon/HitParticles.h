#pragma once
#include <cstdint>
#include <functional>
#include <vector>
#include "cdcMath/Math.h"

namespace dtp { struct HitEffects; struct ParticleKind; }

// Smoke, sparks and splinters where bullets hit. Follows 0x597520 and 0x5933F0, see docs/WEAPONS.md
class HitParticles {
public:
	static constexpr size_t most = 1024, mostEmitters = 64; // then new ones are left out

	struct Look {
		float width, height; // height along the path
		float color[4]; // red, green, blue, alpha. 1 is normal
	};
	struct Particle {
		const dtp::ParticleKind *kind;
		cdc::Vector position, velocity; // per frame of 1/30 s
		cdc::Vector right, up; // of the wall
		float age, life; // frames
		float angle, spin; // radians
		float sizeRandom[3]; // of the first three sizes
		uint8_t tile;

		Look Now() const;
	};

	using Random = std::function<float()>; // from 0 to 1

	// What a surface gets, an id, or 0
	static uint32_t Find(const dtp::HitEffects& effects, uint32_t surface);
	void Start(const dtp::ParticleKind& kind, const cdc::Vector& at, const cdc::Vector& normal, const Random& random);
	void Update(float seconds, const Random& random);
	void Clear() { particles.clear(), emitters.clear(); }
	const std::vector<Particle>& All() const { return particles; }

private:
	struct Emitter { // goes on for some time
		const dtp::ParticleKind *kind;
		cdc::Vector at, right, up, normal;
		float left, due; // frames, particles
	};
	void Emit(const Emitter& from, const Random& random);

	std::vector<Particle> particles;
	std::vector<Emitter> emitters;
};

// Shows them, while a scene is recorded. False if a material is missing. In HitParticlesDraw.cpp
bool PARTICLES_Draw(const HitParticles& particles, const cdc::Matrix& view, const cdc::Vector& eyes);
