#pragma once
#include <cstdint>
#include <set>

namespace dtp { struct IntroDataPlayer; }

// Which augmentations and upgrades the player has, by the ids of their data. An augmentation comes with its
// free upgrades. What the upgrades change (Actor/AugmentationSystem.h) does not follow from it yet.
// Upgrades are given by the index of the augmentation in the player's global data and their index in it.
class PlayerAugmentations {
	std::set<uint32_t> augmentations; // 20 in the augmentation system of retail
	std::set<uint32_t> upgrades; // 2C
	void InstallFree(uint32_t augmentation, uint32_t from);
	void Add(uint32_t augmentation);
public:
	bool IsInstalled(uint32_t augmentation, uint32_t upgrade) const;
	bool CanInstall(uint32_t augmentation, uint32_t upgrade) const; // whether the player could buy it now
	bool Install(uint32_t augmentation, uint32_t upgrade); // if what it needs is there
	void Start(const dtp::IntroDataPlayer *intro); // of a new player. It can be null
	size_t NumUpgrades() const { return upgrades.size(); }
};
