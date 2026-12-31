#pragma once
#include <cstdint>
#include <vector>

struct GlobalDatabase;

struct BodyPartFactor { // serialized
	uint16_t part;
	uint16_t pad2;
	float factor;
};
static_assert(sizeof(BodyPartFactor) == 8);

// Which segments of a person belong to which part of the body, and how much more it hurts there. From the base
// data of the object at A0 and its tune data. Read by cdcResource/CharacterData.cpp
struct BodyParts {
	static constexpr uint16_t Head = 3; // the only one the global data makes worse. TODO: retail looks this up

	struct Range {
		uint16_t part;
		int16_t first, last;
	};
	std::vector<Range> ranges; // parts overlap
	std::vector<BodyPartFactor> factors; // 4DC, added to the global ones
	uint8_t headgear = 0; // 5C, 4 and 2 replace the factor of the head
	struct Replacement { bool own = false; float factor = 1.f; } headgear4, headgear2; // 4E4 and 4EC

	bool Has(uint16_t part, uint32_t segment) const; // 0x6562A0
};

// The damage of a shot is multiplied by it. 0x6661A0
float BODY_DamageFactor(const BodyParts& body, const GlobalDatabase& global, uint32_t segment, uint32_t damageType);
