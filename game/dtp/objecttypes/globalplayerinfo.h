#pragma once
#include <cstdint>

// The layouts are the serialized ones on x86 only. Elsewhere game/GlobalData.cpp fills them.
struct UpgradeInitialValue {
	uint32_t upgradeType; // 0
	uint32_t data; // 4, either float, uint32 or bool
};

struct PlayerEffect { // of scripts, see PlayerState.h
	uint32_t id; // 0
	float duration; // 4, seconds or -1
	uint32_t flags; // 8, any in the first byte: the augmentations fail meanwhile
};

struct UpgradeInfo {
	uint32_t numAugmentations; // 0
	uint32_t *augmentations; // 4, ids of dtp::Augmentation
	uint32_t numInitialValues;
	UpgradeInitialValue *initialValues;
	uint32_t numOverrides; // 10
	UpgradeInitialValue *overrides; // 14, the values while the augmentations fail
	uint32_t numEffects; // 18
	PlayerEffect *effects; // 1C
};

struct GlobalPlayerInfo {
	UpgradeInfo *upgradeInfo; // 0
	char pad4[0xACC];
	uint32_t fallInputMap, pacificFallInputMap; // AD0, while an augmentation breaks a fall. The second one if the player can have no weapon
	char padAD8[0x1B8];
	float fieldOfView; // C90, horizontal, in degrees
	char padC94[0x1B4];
	uint32_t numJensens; // E48
	uint16_t *jensens; // E4C
};

static_assert(sizeof(void*) != 4 || sizeof(UpgradeInfo) == 0x20);
static_assert(sizeof(void*) != 4 || sizeof(GlobalPlayerInfo) == 0xE50);
