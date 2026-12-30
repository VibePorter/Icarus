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

// Of a kind of person, an own DTP section in behaviorarchetype_database
struct NpcSettings {
	uint8_t unknown0[0x2E4];
	uint8_t chanceNear; // 2E4, percent, to look at a player who comes near
	uint8_t chanceNearSpecial; // the same for a state of the player that is not known
	uint8_t unknown2E6[2];
	float nearDistance; // 2E8
};

static_assert(sizeof(void*) != 4 || sizeof(LookAtRule) == 0x24);
static_assert(sizeof(LookAtTuning) == 0x28 && offsetof(NpcSettings, nearDistance) == 0x2E8 && sizeof(NpcSettings) == 0x2EC);

}
