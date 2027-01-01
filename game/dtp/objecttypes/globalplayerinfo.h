#pragma once
#include <cstdint>

// The layouts are the serialized ones on x86 only. Elsewhere game/GlobalData.cpp fills them.
struct UpgradeInitialValue {
	uint32_t upgradeType; // 0
	uint32_t data; // 4, either float, uint32 or bool
};

struct UpgradeInfo {
	uint32_t numAugmentations; // 0
	uint32_t *augmentations; // 4, ids of dtp::Augmentation
	uint32_t numInitialValues;
	UpgradeInitialValue *initialValues;
};

struct GlobalPlayerInfo {
	UpgradeInfo *upgradeInfo; // 0
	char pad4[0xC8C];
	float fieldOfView; // C90, horizontal, in degrees
	char padC94[0x1B4];
	uint32_t numJensens; // E48
	uint16_t *jensens; // E4C
};

static_assert(sizeof(void*) != 4 || sizeof(UpgradeInfo) == 0x10);
static_assert(sizeof(void*) != 4 || sizeof(GlobalPlayerInfo) == 0xE50);
