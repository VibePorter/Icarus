#pragma once
#include <cstdint>
#include <vector>

namespace cdc {

struct SectionRecord;

// What somebody does while nothing happens: a graph of animations, all of one object
struct Occupation {
	enum Kind : uint32_t { Animation = 0, Through = 1, Interruption = 2, Together = 3, AiState = 4 };
	struct State {
		uint32_t kind = Through;
		uint16_t animation = 0xFFFF; // of the object, 0xFFFF for none
		uint16_t otherAnimation = 0xFFFF; // for the other sex, 0xFFFF if it is the same
		uint32_t firstExit = 0, numExits = 0;
	};
	struct Exit {
		uint32_t target;
		int32_t weight; // not taken by itself if it is not positive
		float blend; // frames of 1/30 s
	};
	uint32_t object = 0; // number in the object list
	uint32_t start = 0, end = 0; // states
	std::vector<State> states;
	std::vector<Exit> exits;
};

// False if it is malformed, see readSequencer
bool readOccupation(const SectionRecord& record, uintptr_t address, uint32_t size, Occupation& out);

}
