#pragma once
#include <cstddef>
#include <cstdint>

// How people look at things. The layouts are the serialized ones on x86 only.
namespace dtp {

// An occasion to look at something, from the table of GlobalDatabase. 0x673C80
struct LookAtRule {
	enum Part : uint32_t { Use = 0, Block = 1, Pass = 2 }; // the last two do not look
	const char *name;
	uint32_t priority; // the lowest one counts
	uint32_t part2; // 8, what the parts of the body do
	uint32_t part1; // C
	uint32_t part0; // 10
	uint32_t eyes; // 14
	float duration; // 18, seconds, or -1 for no end
	uint32_t chance; // 1C, percent
	uint32_t tuning; // 20, id of a LookAtTuning, else the default
};

// How fast a part follows: the factors of a PID controller
struct LookAtGains {
	float p, i, d;
};

struct LookAtTuning {
	uint32_t id;
	LookAtGains gains[3];
};

// How long something has to be seen until a person reacts, by its distance. Sorted
struct ReactionCurve {
	struct Point {
		float metres;
		float seconds;
	};
	uint32_t count;
	const Point *points;

	float Seconds(float distance) const; // in units. 0 without points, 0x64A970
};

// Of a kind of person, an own DTP section in behaviorarchetype_database. Full and partly is how well
// they see it: retail only sees things fully that are no people
struct NpcSettings {
	uint8_t unknown0[0x70];
	// In units. How people choose cover, 0x79D070 and 0x79C6F0
	float coverWay; // 70, the longest way there
	float coverKeepAway; // 74, from the threat, on that way
	uint8_t unknown78[8];
	float coverSpacing; // 80, between two people
	uint8_t unknown84[0x1D4-0x84];
	uint32_t numIgnoredNoises; // 1D4, 0x790090
	const uint32_t *ignoredNoises; // 1D8, kinds
	uint8_t unknown1DC[0x268-0x1DC];
	ReactionCurve disturbanceFull; // 268, until they look what it is
	uint8_t unknown270[0x10];
	ReactionCurve disturbancePartly; // 280
	uint8_t unknown288[0x10];
	ReactionCurve threatFull; // 298, from then on until they attack
	uint8_t unknown2A0[0x10];
	ReactionCurve threatPartly; // 2B0
	uint8_t unknown2B8[0x2C];
	uint8_t chanceNear; // 2E4, percent, to look at a player who comes near
	uint8_t chanceNearSpecial; // the same for a state of the player that is not known
	uint8_t unknown2E6[2];
	float nearDistance; // 2E8
};

static_assert(sizeof(void*) != 4 || sizeof(LookAtRule) == 0x24);
static_assert(sizeof(LookAtTuning) == 0x28);
static_assert(sizeof(void*) != 4 || (offsetof(NpcSettings, ignoredNoises) == 0x1D8 && offsetof(NpcSettings, threatPartly) == 0x2B0 && offsetof(NpcSettings, coverSpacing) == 0x80 && offsetof(NpcSettings, nearDistance) == 0x2E8 && sizeof(NpcSettings) == 0x2EC));

}
