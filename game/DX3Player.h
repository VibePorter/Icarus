#pragma once
#include <cstdint>
#include <map>
#include "cdcWorld/Player.h"
#include "cdcWorld/UserDataComponent.h"
#include "game/Actor/HealthSystem.h"
#include "game/PlayerAugmentations.h"
#include "game/PlayerState.h"
#include "game/Weapon/Weapon.h"

class ObjectiveManager;
struct GameTracker;
struct Player;

// How many of each pickup the player has, by the id of their data, also money. Retail keeps items in
// slots of a grid (Actor/InventoryPlayer.h), so they can fail to fit and weapons have a state, like
// the rounds in them. Neither is here.
class PlayerPickups {
	std::map<uint32_t, int32_t> counts;
public:
	int32_t Count(uint32_t pickup) const {
		const auto it = counts.find(pickup);
		return it == counts.end() ? 0 : it->second;
	}
	void Add(uint32_t pickup, int32_t count) {
		if (count > 0 && counts[pickup] <= INT32_MAX - count)
			counts[pickup] += count;
	}
	void Remove(uint32_t pickup, int32_t count) { // as many as there are
		if (count >= Count(pickup))
			counts.erase(pickup);
		else if (count > 0)
			counts[pickup] -= count;
	}
};

struct WeaponKind;

class DX3Player : public cdc::CdcPlayer {
public:
	Player *player; // 8
	// ContextualActionManager *contextualActionManager = nullptr; // 24
	ObjectiveManager *objectiveManager = nullptr; // 30
	PlayerPickups pickups;
	PlayerAugmentations augmentations;
	HealthSystem health; // comes along to other levels
	EnergySystem energy; // the same
	AugmentationFailure failure; // not in other levels
	float fallHeight = 0.f; // so far
	bool stopsUpdates = false; // a script holds energy and health as they are
	Weapon weapon; // the one in the hands or put away. Others are not remembered, see Weapon/WeaponUpdate.h
	uint32_t weaponPickup = 0; // which one it is
	bool endlessAmmunition = false; // reloading takes no rounds from the pickups, and works without any
	bool triggersCommentary = false; // the key went down in this frame
	bool hasEquipment = false; // of the first spawn point. It stays when the player goes to another level

	bool init();
	bool method_4();
	bool uninit_a();
	bool uninit_b();

	const WeaponKind *CarriedWeapon(); // null if the player has none that works
	void GiveEquipment(const dtp::IntroDataPlayer *intro); // null if the spawn point has no such data
	void TakeEquipment(); // for a new game
};

void setupDX3PlayerDelegate();

class PlayerPair {
	DX3Player *player[2];
	int playerIndex;
public:
	PlayerPair();
	DX3Player *getPlayer0() { return player[0]; }
	DX3Player *getPlayer() { return player[playerIndex]; }

	static PlayerPair *s_pair;
	static void init();
	static bool unknown(cdc::CdcPlayer *player);
	static void uninit_b();
	static void uninit_a();
};

struct Player : InstanceUserData { // sizeof(Player) == 0x120
	static void Init(Instance*, GameTracker*);
	~Player() override;
};

class DXPlayerAPI : public cdc::PlayerAPI {
	DX3Player *cdcPlayer;
public:
	DXPlayerAPI(DX3Player *cdcPlayer) : cdcPlayer(cdcPlayer) {}
	float getHealth() override; // 4
	// method_8
	// ...
	// method_48
};
