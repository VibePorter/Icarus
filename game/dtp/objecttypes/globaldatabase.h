#pragma once
#include <cstddef>
#include <cstdint>
#include "cdc/dtp/lookat.h"
#include "game/Actor/BodyParts.h"
#include "game/Actor/HealthSystem.h"
#include "game/GlobalParamManager.h"

struct GlobalParamInit;

// The layouts are the serialized ones on x86 only. Elsewhere game/GlobalData.cpp fills them.
struct ScaleformString {
	char *string;
	uint32_t stringId;
};

struct GoalDesc {
	const char *name;
	char pad4[0x74];
};

// Something that lines of people can depend on. Their conditions name one of the values.
struct BarkFact {
	const char *name;
	uint32_t type; // 4
	uint32_t unknown8[2];
	uint32_t numValues; // 10
	const uint32_t *values; // 14
};

// A group of people, and what they think of others
struct Faction {
	enum Attitude : uint32_t { HostileToPlayer = 4 }; // 3 is friendly (0x64C150), others depend on more
	struct Relation {
		uint32_t faction;
		uint32_t kind; // 3 is a friend, 0x64A260
	};
	const char *name; // 0
	uint32_t flags; // 4
	uint32_t attitude; // 8
	uint32_t unknownC;
	uint32_t numRelations; // 10
	const Relation *relations; // 14
};

struct GlobalDatabase {
	uint32_t pad0;
	uint32_t pad4;
	uint32_t numGoals; // 8
	GoalDesc *goals; // C
	uint32_t numFactions; // 10
	const Faction *factions; // 14
	char pad18[8];
	uint32_t numFacts; // 20
	BarkFact *facts; // 24
	char pad28[0x44];
	uint32_t numLookAtRules; // 6C
	dtp::LookAtRule *lookAtRules; // 70
	char pad74[0x18];
	ScaleformString *scaleformStrings; // 8C
	uint32_t numScaleformStrings; // 90
	char pad94[0x13c];
	const char *newGameMap; // 1D0
	uint32_t pad1d4;
	uint32_t pad1d8;
	uint32_t numBarksEvents; // 1DC
	const char **barkEvents; // 1E0
	char pad1e4[8];
	uint32_t barkPlayerInteract; // 1EC, one of the events
	char pad1f0[0x60];
	dtp::LookAtGains lookAtGains[3]; // 250, the default
	uint32_t numLookAtTunings; // 274
	dtp::LookAtTuning *lookAtTunings; // 278
	uint32_t lookAtPlayerNear; // 27C, numbers of rules
	uint32_t lookAtPlayerNearSpecial; // 280
	char pad284[0x194];
	HealthDifficulty difficulties[3]; // 418, from easy to hard
	char pad478[0x24];
	uint32_t numBodyPartFactors; // 49C, the first that fits counts
	BodyPartFactor *bodyPartFactors; // 4A0
	float headgear4Factor; // 4A4, see BodyParts
	float headgear2Factor; // 4A8
	char pad4AC[0x18];
	GlobalParamInit globalParamInit; // 4C4
};

static_assert(sizeof(void*) != 4 || (sizeof(GoalDesc) == 0x78 && sizeof(BarkFact) == 0x18));
static_assert(sizeof(void*) != 4 || (sizeof(GlobalDatabase) == 0x5B0 && offsetof(GlobalDatabase, scaleformStrings) == 0x8C && offsetof(GlobalDatabase, difficulties) == 0x418 && offsetof(GlobalDatabase, bodyPartFactors) == 0x4A0 && offsetof(GlobalDatabase, globalParamInit) == 0x4C4));
