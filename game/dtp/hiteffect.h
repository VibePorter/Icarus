#pragma once
#include <cstddef>
#include <cstdint>

namespace cdc { class IMaterial; }

namespace dtp {

// What happens where a bullet hits: fx_bullet_hit_master.datfxi chooses by the surface between .fxfxa files, each
// of these lists kinds of particles, and all of those are in one .datdfx. What the pads hold is not known or not
// used. Pointers in them are zero in native builds.

struct HitEffects { // .datfxi
	struct Choice {
		uint32_t bits;
		uint32_t pad4[2]; // always 1 and 50
		uint32_t effect; // C, a HitEffect

		uint32_t Surface() const { return bits >> 4 & 0xFF; } // CollisionFace::surface
	};
	static constexpr uint32_t end = 0xFFFF; // the bits after the last one
	static constexpr uint32_t most = 63; // that are read here

	uint32_t pad0[4];
	Choice choices[most + 1]; // 10
};

struct HitEffect { // .fxfxa
	struct Part {
		uint32_t bits; // HitEffects::end after the last one
		uint32_t pad4;
		uint16_t type; // 8
		uint16_t index; // A, in ParticleKinds
		uint32_t padC;
	};
	enum : uint16_t { Particles = 3 }; // the only type here
	static constexpr uint32_t most = 15; // that are read here

	uint32_t file; // 0, the ParticleKinds
	Part *parts; // 4
};

// How particles come up, move and look. Lengths are for a frame of 1/30 s. Read by 0x597520, used by 0x5933F0.
struct ParticleKind {
	enum Shape : uint8_t { Ball = 0, Box = 1, HalfBall = 2, Circle = 3 }; // others are not known
	enum : uint8_t { Lies = 1, FollowsPath = 2 }; // else it faces the camera
	struct SpeedKey { float percent, factor; }; // at this part of the life

	float size0; // 0
	uint8_t bits4;
	uint8_t facing; // 5
	uint8_t pad6[0x16];
	float radius; // 1C, where they come up, for all shapes but the box
	float velocity[3]; // 20, z is away from the wall
	float velocityRandom[3]; // 2C, added or taken away, at most
	float acceleration[3]; // 38, in the axes of the world
	float outwards[2]; // 44, speed away from `middle`, between these
	uint32_t pad4C[2];
	uint8_t circles; // 54, around an axis. TODO
	uint8_t goesOutwards; // 55
	uint8_t pad56[2];
	float middle[3]; // 58
	uint32_t pad64[14];
	uint8_t colors[4][4]; // 9C, red, green, blue, alpha. 128 is 1
	uint32_t padAC[2];
	int16_t emitFrames; // B4, 0 = all at once
	int16_t emitFramesRandom; // B6, half of it is added or taken away
	int16_t life; // B8, frames
	uint8_t padBA[2];
	float count; // BC, at once or per frame, below zero one in so many frames
	float countRandom; // C0
	uint32_t padC4;
	float offset[3]; // C8, where the middle of the shape is
	uint32_t padD4[4];
	uint8_t shape; // E4
	uint8_t padE5[3];
	float innerRadius; // E8
	uint32_t padEC[3];
	uint8_t lifeRandom; // F8, frames, added or taken away
	uint8_t padF9[3];
	float size3, size3Random; // FC. Sizes below zero are like the one before
	float size0Random; // 104, added or taken away
	uint32_t pad108[18];
	float size1, size1Random; // 150
	float size2, size2Random; // 158
	int16_t pad160;
	int16_t colorTimes[2]; // 162, percent of the life for the second and the third one, the last one is at the end
	int16_t pad166[3];
	int16_t sizeTimes[2]; // 16C, below zero like the colors
	uint32_t pad170[3];
	float stretch[4]; // 17C, length to width, if it follows its path
	uint32_t pad18C;
	int16_t angle, angleRandom; // 190, degrees
	float spin, spinRandom; // 194, degrees per frame. Half of the second is added or taken away
	uint32_t pad19C[16];
	float box[3]; // 1DC, from the middle to the sides
	uint32_t pad1E8[8];
	const SpeedKey *speeds; // 208, factors of the velocity
	uint32_t numSpeeds; // 20C, in the low four bits
	uint32_t pad210[3];
	cdc::IMaterial *material; // 21C
	uint32_t pad220[2];
	uint8_t columns, rows, tiles, firstTile; // 228, tiles from 1 on. All zero without
	uint32_t pad22C[6];
};

struct ParticleKinds { // .datdfx
	uint32_t pad0[2];
	ParticleKind *kinds; // 8
	uint32_t numKinds; // C
};

static_assert(sizeof(HitEffects::Choice) == 0x10 && sizeof(HitEffect::Part) == 0x10);
static_assert(offsetof(ParticleKind, radius) == 0x1C && offsetof(ParticleKind, circles) == 0x54 && offsetof(ParticleKind, colors) == 0x9C);
static_assert(offsetof(ParticleKind, emitFrames) == 0xB4 && offsetof(ParticleKind, offset) == 0xC8 && offsetof(ParticleKind, shape) == 0xE4);
static_assert(offsetof(ParticleKind, lifeRandom) == 0xF8 && offsetof(ParticleKind, size1) == 0x150 && offsetof(ParticleKind, colorTimes) == 0x162);
static_assert(offsetof(ParticleKind, sizeTimes) == 0x16C && offsetof(ParticleKind, stretch) == 0x17C && offsetof(ParticleKind, angle) == 0x190);
static_assert(offsetof(ParticleKind, box) == 0x1DC && offsetof(ParticleKind, speeds) == 0x208);
static_assert(sizeof(void*) != 4 || (sizeof(ParticleKind) == 0x244 && offsetof(ParticleKind, material) == 0x21C && offsetof(ParticleKind, columns) == 0x228));

}
