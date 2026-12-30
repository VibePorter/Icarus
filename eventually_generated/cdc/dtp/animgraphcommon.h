#pragma once
#include <cstdint>

namespace dtp {

struct AnimStateGraph;

// A value that the game computes. Only the function calls that conditions use are known.
struct GameValue {
	uint8_t unknown[0x1F];
	uint8_t type; // 2 for a call
	const uint32_t *call; // 20, the first word is the id of the script
};

static_assert(sizeof(void*) != 4 || sizeof(GameValue) == 0x24);

struct ConditionArg {
	uint32_t descriptor;
	const uint32_t *data; // of a symbol, its number is the word at 0x10
};

struct TransitionCondition {
	uint32_t type; // 0 to 4 are of the engine, others are of the game
	uint8_t negate;
	union { // 8
		const GameValue *value; // of type 0xB
		uint32_t variable; // of types 3 and 4, a number of the animation component
		uint32_t timeComparison; // of types 0 to 2, like `comparison`
	};
	union { // C
		uint32_t numArgs; // of type 0xB
		uint32_t comparison; // of type 3: <, <=, ==, >=, >
		float time; // of types 0 and 1 in frames of 1/30 s, of type 2 in percent
	};
	union { // 10
		const ConditionArg *args; // of type 0xB
		float compare; // of type 3, the variable is compared with it
	};
};

static_assert(sizeof(void*) != 4 || sizeof(TransitionCondition) == 0x14);

struct AnimGraphExt { // guessed name
	uint16_t mode;
	uint16_t animId;
};

struct AnimGraphRootRef {
	AnimStateGraph *graph;
	AnimGraphExt *ext;
#ifdef ICARUS_NATIVE_RESOURCES
	uint32_t extSize; // bytes from ext to the end of its section
#endif
};

}