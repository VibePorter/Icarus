#pragma once
#include <cstddef>
#include <cstdint>

namespace cdc { class IMaterial; }

namespace dtp {

struct SoundPlex;

// What happens where a bullet hits: fx_bullet_hit_master.datfxi chooses by the surface between .fxfxa files, each
// of these lists kinds of particles, and all of those are in one .datdfx. What the pads hold is not known or not
// used. Pointers in them are zero in native builds. Objects start other .fxfxa files with their steps.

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

struct HitEffect { // .fxfxa, what happens one after the other. Read by 0x605950
	// Followed by as many words as the upper four bits say
	struct Part {
		enum Kind { Sound = 0, Effect = 1 }; // 2 is not known
		static constexpr uint16_t end = 0xFFFF; // the bits after the last one
		uint16_t bits;
		int16_t frame; // of 1/30 s
		uint32_t pad4; // the lower byte is a filter that no start here uses

		uint32_t NumWords() const { return bits >> 12; }
		const uint32_t *Words() const { return reinterpret_cast<const uint32_t*>(this + 1); }
		int16_t Half(uint32_t i) const { return i < NumWords() * 2 ? int16_t(Words()[i / 2] >> i % 2 * 16) : int16_t(0); }
		bool IsOn() const { return !(bits & 4) && !(bits & 0x3F0); } // the latter is a filter as well
		Kind What() const { return Kind(bits & 3); }
		const Part *Next() const { return reinterpret_cast<const Part*>(Words() + NumWords()); }

		// Of an effect, by 0x5808C0
		uint16_t Type() const { return uint16_t(Half(0)); }
		// Of a sound, by 0x605370
		bool SoundFollows() const { return Words()[0] >> 8 & 1; }
		bool SoundIsEverywhere() const { return Words()[0] >> 8 & 2; }
		int16_t SoundMarker() const { return Half(1); }
	};
	enum Type : uint16_t {
		Particles = 3, // half 1 is the index in ParticleKinds, half 2 the marker instead of that of the kind, or 0
		EndEmitters = 21, // those with the id in half 1, -1 for all
		EndEmittersToo = 26,
		EndTrails = 24, EndTrailsToo = 27, // these two are of effects that do not exist here
		RemoveParticles = 44, // those of the group in half 1
		Light = 68, // word 1 is a reference to an EffectLight, word 2 the seconds. 0x718780
		CallScript = 72, // word 1 is a pointer to a call as in a cinematic, see CinematicCues.h. 0x773D20
	};
	static constexpr uint32_t mostWords = 1024; // that are read here

	// Does what is due from one frame up to, but not at, another. False if nothing is left for later. 0x605950
	template<class Do>
	bool Play(float from, float to, Do start) const {
		bool isLeft = false;
		for (const Part *part = parts; part && part->bits != Part::end; part = part->Next()) {
			if (part->IsOn() && from <= part->frame && part->frame < to)
				start(*part);
			isLeft |= part->frame >= to;
		}
		return isLeft;
	}

	float Real(const Part& part, uint32_t i) const { return i < part.NumWords() ? reinterpret_cast<const float*>(part.Words())[i] : 0.f; }

	// References are an id, or on x86 the address of the data if it is loaded. DTPDataSection::getId takes both
	uint32_t file; // 0, a reference to the ParticleKinds
	const Part *parts; // 4
#ifdef ICARUS_NATIVE_RESOURCES
	struct Call { uint32_t script, object; }; // as in CinematicCue
	const Call *calls; // the words of the parts have the index, as for the sounds
	SoundPlex *const *sounds;
	SoundPlex *Sound(const Part& part) const { return sounds[part.Words()[1]]; }
#else
	SoundPlex *Sound(const Part& part) const { return reinterpret_cast<SoundPlex*>(part.Words()[1]); }
#endif
};

// How particles come up, move and look. Lengths are for a frame of 1/30 s. Read by 0x597520, used by 0x5933F0.
struct ParticleKind {
	enum Shape : uint8_t { Ball = 0, Box = 1, HalfBall = 2, Circle = 3 }; // others are not known
	enum : uint8_t { Lies = 1, FollowsPath = 2 }; // else it faces the camera
	struct SpeedKey { float percent, factor; }; // at this part of the life
	// A place on an object: 0 and up for a segment, below for a marker with that id. Read by 0x590C30
	struct Marker {
		static constexpr int16_t none = -127;
		uint32_t kind; // 1 if the object has a list of them. TODO: none was seen, they would be 0
		uint32_t at;
#ifdef ICARUS_NATIVE_RESOURCES
		int16_t Value() const { return int16_t(at); } // the converter put it there
#else
		int16_t Value() const { return at && kind != 1 ? *reinterpret_cast<const int16_t*>(at) : int16_t(0); }
#endif
	};

	float size0; // 0
	uint8_t bits4;
	uint8_t facing; // 5
	uint8_t pad6[6];
	Marker start; // C, where they come up
	uint32_t pad14[2];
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
	int16_t emitFrames; // B4, 0 = all at once, -1 = until it is ended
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
	uint16_t padEC;
	int8_t id; // EE, of what emits them, to end it
	uint8_t padEF;
	uint32_t padF0[2];
	uint8_t lifeRandom; // F8, frames, added or taken away
	uint8_t padF9[3];
	float size3, size3Random; // FC. Sizes below zero are like the one before
	float size0Random; // 104, added or taken away
	uint32_t pad108[4];
	Marker turnsSpeed; // 118, whose axes the speed has. The world's if there is none
	uint32_t pad120[5];
	Marker attached; // 134, they move along with it and have its axes
	Marker turnsPlace; // 13C, as for the speed
	uint32_t pad144[3];
	float size1, size1Random; // 150
	float size2, size2Random; // 158
	int16_t pad160;
	int16_t colorTimes[2]; // 162, percent of the life for the second and the third one, the last one is at the end
	int16_t pad166[3];
	int16_t sizeTimes[2]; // 16C, below zero like the colors
	uint32_t pad170[3];
	float stretch[4]; // 17C, length to width, if it follows its path
	uint16_t pad18C;
	uint8_t group; // 18E, of the particles, to remove them
	uint8_t pad18F;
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

static_assert(sizeof(HitEffects::Choice) == 0x10 && sizeof(HitEffect::Part) == 8);
static_assert(offsetof(ParticleKind, radius) == 0x1C && offsetof(ParticleKind, circles) == 0x54 && offsetof(ParticleKind, colors) == 0x9C);
static_assert(offsetof(ParticleKind, emitFrames) == 0xB4 && offsetof(ParticleKind, offset) == 0xC8 && offsetof(ParticleKind, shape) == 0xE4);
static_assert(offsetof(ParticleKind, lifeRandom) == 0xF8 && offsetof(ParticleKind, size1) == 0x150 && offsetof(ParticleKind, colorTimes) == 0x162);
static_assert(offsetof(ParticleKind, sizeTimes) == 0x16C && offsetof(ParticleKind, stretch) == 0x17C && offsetof(ParticleKind, angle) == 0x190);
static_assert(offsetof(ParticleKind, start) == 0xC && offsetof(ParticleKind, id) == 0xEE && offsetof(ParticleKind, turnsSpeed) == 0x118);
static_assert(offsetof(ParticleKind, attached) == 0x134 && offsetof(ParticleKind, turnsPlace) == 0x13C && offsetof(ParticleKind, group) == 0x18E);
static_assert(offsetof(ParticleKind, box) == 0x1DC && offsetof(ParticleKind, speeds) == 0x208);
static_assert(sizeof(void*) != 4 || (sizeof(ParticleKind) == 0x244 && offsetof(ParticleKind, material) == 0x21C && offsetof(ParticleKind, columns) == 0x228));

}
