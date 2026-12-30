#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// One of the upgrades of an augmentation. The first with isUpgrade == 0 is the augmentation itself.
struct AugmentationNode {
	uint8_t gap0[8];
	uint32_t isUpgrade; // 8
	uint32_t dwordC;
	uint32_t upgradeId; // 10, id of an AugmentationUpgrade. Something else if it is no upgrade
	uint32_t dword14;
	uint32_t cost; // 18, only of the augmentation
	uint8_t gap1C[0x5C-0x1C]; // the last two words are the links that start here, also found in the list of all
};

struct AugmentationLink { // `to` needs `from`
	uint32_t from;
	uint32_t to;
};

struct Augmentation {
	uint32_t numNodes; // 0
	AugmentationNode *nodes; // 4
	uint32_t numLinks; // 8
	AugmentationLink *links; // C
};

struct AugmentationUpgrade {
	uint32_t cost; // 0
	// more follows: strings and the values that it changes
};

static_assert(sizeof(AugmentationNode) == 0x5C && offsetof(AugmentationNode, cost) == 0x18);

}
