#include <cstdio>
#include <vector>
#include "PlayerAugmentations.h"
#include "cdcResource/DTPTypes.h"
#include "game/dtp/augmentation.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"
#include "game/dtp/objecttypes/playerintro.h"

using namespace cdc;

extern GlobalPlayerInfo *globalPlayerInfo;

static uint32_t numAugmentations() {
	const UpgradeInfo *info = globalPlayerInfo ? globalPlayerInfo->upgradeInfo : nullptr;
	return info && info->augmentations ? info->numAugmentations : 0;
}

static uint32_t idOf(uint32_t augmentation) { return globalPlayerInfo->upgradeInfo->augmentations[augmentation]; }

static const dtp::Augmentation *find(uint32_t augmentation) { // null if it is not loaded
	return augmentation < numAugmentations() ? getDtp<dtp::Augmentation>(idOf(augmentation)) : nullptr;
}

static const dtp::AugmentationNode *findUpgrade(uint32_t augmentation, uint32_t upgrade) {
	const dtp::Augmentation *data = find(augmentation);
	return data && upgrade < data->numNodes && data->nodes[upgrade].isUpgrade ? &data->nodes[upgrade] : nullptr;
}

bool PlayerAugmentations::IsInstalled(uint32_t augmentation, uint32_t upgrade) const { // 0x65C770
	const auto *node = findUpgrade(augmentation, upgrade);
	return node && upgrades.count(node->upgradeId);
}

// Whether every upgrade that it needs is there. 0x65C7C0
static bool hasRequired(const dtp::Augmentation& data, uint32_t upgrade, const std::set<uint32_t>& installed) {
	for (uint32_t i = 0; i < data.numLinks; i++) {
		const auto [from, to] = data.links[i];
		if (to == upgrade && from < data.numNodes && data.nodes[from].isUpgrade && !installed.count(data.nodes[from].upgradeId))
			return false;
	}
	return true;
}

// Whether links lead to it from the augmentation itself. 0x65BB70
static bool isReachable(const dtp::Augmentation& data, uint32_t upgrade) {
	std::vector<bool> seen(data.numNodes);
	std::vector<uint32_t> next {upgrade};
	seen[upgrade] = true;
	while (!next.empty()) {
		const uint32_t at = next.back();
		next.pop_back();
		for (uint32_t i = 0; i < data.numLinks; i++) {
			const auto [from, to] = data.links[i];
			if (to != at || from >= data.numNodes || seen[from])
				continue;
			if (!data.nodes[from].isUpgrade)
				return true;
			seen[from] = true;
			next.push_back(from);
		}
	}
	return false;
}

bool PlayerAugmentations::CanInstall(uint32_t augmentation, uint32_t upgrade) const { // 0x7CC020
	const auto *node = findUpgrade(augmentation, upgrade);
	if (!node || !augmentations.count(idOf(augmentation)) || upgrades.count(node->upgradeId))
		return false;
	const auto& data = *find(augmentation);
	return hasRequired(data, upgrade, upgrades) && isReachable(data, upgrade);
}

bool PlayerAugmentations::Install(uint32_t augmentation, uint32_t upgrade) { // 0x65DE10
	const auto *node = findUpgrade(augmentation, upgrade);
	if (!node || upgrades.count(node->upgradeId) || !hasRequired(*find(augmentation), upgrade, upgrades))
		return false;
	upgrades.insert(node->upgradeId);
	InstallFree(augmentation, upgrade);
	return true;
}

void PlayerAugmentations::InstallFree(uint32_t augmentation, uint32_t from) { // 0x65DE90
	const auto& data = *find(augmentation);
	for (uint32_t i = 0; i < data.numLinks; i++) {
		if (data.links[i].from != from)
			continue;
		const auto *node = findUpgrade(augmentation, data.links[i].to);
		const auto *upgrade = node ? getDtp<dtp::AugmentationUpgrade>(node->upgradeId) : nullptr;
		if (upgrade && !upgrade->cost)
			Install(augmentation, data.links[i].to);
	}
}

static uint32_t rootOf(const dtp::Augmentation& data) {
	uint32_t root = 0;
	while (root < data.numNodes && data.nodes[root].isUpgrade) root++;
	return root;
}

void PlayerAugmentations::Add(uint32_t augmentation) { // 0x65DF50
	const auto *data = find(augmentation);
	const uint32_t root = data ? rootOf(*data) : 0;
	if (!data || root == data->numNodes || !augmentations.insert(idOf(augmentation)).second)
		return;
	InstallFree(augmentation, root);
}

void PlayerAugmentations::Start(const dtp::IntroDataPlayer *intro) { // 0x65E390
	*this = {};
	for (uint32_t i = 0; i < numAugmentations(); i++) { // 0x65E010
		const auto *data = find(i);
		const uint32_t root = data ? rootOf(*data) : 0;
		if (data && root < data->numNodes && !data->nodes[root].cost)
			Add(i);
	}
	for (uint32_t i = 0; intro && i < intro->numAugmentations; i++) {
		const auto& start = intro->augmentations[i];
		Add(start.index);
		for (bool again = true; again;) { // they can be in any order
			again = false;
			for (uint32_t j = 0; j < start.numUpgrades; j++)
				again |= Install(start.index, start.upgrades[j]);
		}
		for (uint32_t j = 0; j < start.numUpgrades; j++)
			if (!IsInstalled(start.index, start.upgrades[j]))
				fprintf(stderr, "Player: cannot install upgrade %u of augmentation %u\n", start.upgrades[j], start.index);
	}
}
