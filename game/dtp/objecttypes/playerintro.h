#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// What a new player has at a spawn point. The layouts are the serialized ones on x86 only.
// Elsewhere cdcWorld/IntroExtraDataConvert.cpp fills them.
struct InitialItem {
	uint32_t pickup; // 0, id of its data
	uint32_t dword4;
	uint32_t dword8;
	uint32_t count; // C
	uint8_t isCustom; // 10, whether 14 to 24 describe the state of a weapon
	uint8_t gap11[0x28-0x11];
	uint16_t loaded; // 28, rounds in the weapon
	uint16_t word2A;
};

struct InitialAugmentation {
	uint32_t index; // 0, see UpgradeInfo
	uint32_t numUpgrades; // 4
	uint32_t *upgrades; // 8, indices
};

struct IntroDataPlayer {
	static constexpr uint32_t kType = 0x40B;
	static constexpr uint32_t Pacific = 2; // can have no weapon in the hands
	static constexpr uint32_t Holstered = 3; // either flag: the primary weapon is not in the hands at first (0x78A023, 0x66F9E3)

	uint32_t type; // 0
	uint32_t primaryWeapon; // 4, index of an item or -1
	uint32_t secondaryWeapon; // 8
	uint32_t dwordC;
	uint32_t numItems; // 10
	InitialItem *items; // 14
	uint32_t flags; // 18
	uint32_t hudGroups; // 1C, id of dtp::HudGroups
	uint32_t inputMap; // 20, id of a dtp::InputMap
	uint32_t sprintInputMap; // 24, while sprinting
	uint32_t ironsightInputMap; // 28, while aiming
	uint32_t playerModel; // 2C, see GlobalPlayerInfo::jensens
	void *ptr30; // not used, null in native builds
	uint32_t dword34[2];
	uint32_t numAugmentations; // 3C
	InitialAugmentation *augmentations; // 40
};

static_assert(sizeof(InitialItem) == 0x2C);
static_assert(sizeof(void*) != 4 || (sizeof(InitialAugmentation) == 0xC && sizeof(IntroDataPlayer) == 0x44));

}
