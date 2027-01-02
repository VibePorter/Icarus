#include "DX3Player.h"
#include "Weapon/WeaponKinds.h"
#include "GameState.h"
#include "ObjectiveManager.h"
#include "cdcWorld/Instance.h"
#include "game/Actor/HealthUpdate.h"
#include "game/dtp/objecttypes/playerintro.h"

bool DX3Player::init() {
	// TODO
	if (!objectiveManager)
		objectiveManager = new ObjectiveManager(this);
	return true;
}

bool DX3Player::method_4() {
	objectiveManager->deactivateAll();
	// TODO
	return true;
}

bool DX3Player::uninit_a() {
	// TODO
	if (objectiveManager) {
		delete objectiveManager;
		objectiveManager = nullptr;
	}
	// TODO
	return true;
}

bool DX3Player::uninit_b() {
	// TODO
	return true;
}

const WeaponKind *DX3Player::CarriedWeapon() {
	if (const WeaponKind *kind = WEAPON_FindKind(weaponPickup); kind && pickups.Count(weaponPickup))
		return kind;
	for (const WeaponKind& kind : weaponKinds)
		if (pickups.Count(kind.pickup)) {
			weaponPickup = kind.pickup;
			weapon = {};
			return &kind;
		}
	return nullptr;
}

// What a new player has. 0x789EB0, the items 0x66F8F0. TODO: a secondary weapon, and
// flags and other members of the data
void DX3Player::GiveEquipment(const dtp::IntroDataPlayer *intro) {
	hasEquipment = true;
	augmentations.Start(intro);
	for (uint32_t i = 0; intro && i < intro->numItems; i++) {
		const dtp::InitialItem& item = intro->items[i];
		pickups.Add(item.pickup, int32_t(item.count));
		const bool isPrimary = i == intro->primaryWeapon;
		if (WEAPON_FindKind(item.pickup) && (isPrimary || !weaponPickup)) {
			weaponPickup = item.pickup;
			weapon = {};
			if (item.isCustom)
				weapon.Load(item.loaded);
			weapon.drawn = isPrimary && !(intro->flags & dtp::IntroDataPlayer::Holstered);
		}
	}
}

void DX3Player::TakeEquipment() {
	pickups = {};
	augmentations = {};
	health = {};
	energy = {};
	weapon = {};
	weaponPickup = 0;
	endlessAmmunition = false;
	hasEquipment = false;
}

// -------------------------------------------------------------------------- //

PlayerPair *PlayerPair::s_pair = nullptr;

void PlayerPair::init() {
	if (!s_pair)
		s_pair = new PlayerPair();
}

PlayerPair::PlayerPair() {
	playerIndex = 0;
	player[0] = new DX3Player();
	if (cdc::CdcPlayer::s_delegate)
		cdc::CdcPlayer::s_delegate->init(player[0]);
}

bool PlayerPair::unknown(cdc::CdcPlayer *player) {
	if (cdc::CdcPlayer::s_delegate)
		return cdc::CdcPlayer::s_delegate->method_4(player);
	return false;
}

void PlayerPair::uninit_b() {
	auto *player = s_pair->player[0];
	if (player && cdc::CdcPlayer::s_delegate)
		cdc::CdcPlayer::s_delegate->uninit_b(player);
}

void PlayerPair::uninit_a() {
	if (s_pair) {
		auto *player = s_pair->player[0];
		if (cdc::CdcPlayer::s_delegate)
			cdc::CdcPlayer::s_delegate->uninit_a(player);
		if (player)
			delete player;
		delete s_pair;
		s_pair = nullptr;
	}
}

// -------------------------------------------------------------------------- //

void Player::Init(Instance *instance, GameTracker*) {
	// TODO
	auto *cdcPlayer = PlayerPair::s_pair->getPlayer();
	auto *player = new Player();
	delete cdcPlayer->playerAPI;
	auto *api = new DXPlayerAPI(cdcPlayer);
	UserDataComponent::CreateIfNeeded(instance)->userData = player;
	cdcPlayer->instance = instance;
	cdcPlayer->player = player;
	cdcPlayer->playerAPI = api;
	HEALTH_InitPlayer(instance, !cdcPlayer->hasEquipment);
	PLAYER_SetFailure({});
	cdcPlayer->stopsUpdates = false;
	auto *intro = static_cast<const dtp::IntroDataPlayer*>(instance->introData);
	if (intro && intro->type != dtp::IntroDataPlayer::kType)
		intro = nullptr;
	PlayerControls controls;
	if (intro) // also for a player who comes from another level. 0x789EB0
		controls = {intro->inputMap, 0, intro->hudGroups, (intro->flags & dtp::IntroDataPlayer::Pacific) != 0};
	GAME_SetControls(controls);
	if (!cdcPlayer->hasEquipment) {
		cdcPlayer->GiveEquipment(intro);
		cdcPlayer->energy.Start(PLAYER_GetEnergyValues());
	}
}

Player::~Player() {
	// deleted together with its instance
	auto *cdcPlayer = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	if (!cdcPlayer || cdcPlayer->player != this)
		return;
	delete cdcPlayer->playerAPI;
	cdcPlayer->playerAPI = nullptr;
	cdcPlayer->player = nullptr;
	cdcPlayer->instance = nullptr;
}

// -------------------------------------------------------------------------- //

class DX3PlayerDelegate : public cdc::CdcPlayer::IDelegate {
public:
	bool init(cdc::CdcPlayer *cdcPlayer) override { return static_cast<DX3Player*>(cdcPlayer)->init(); }
	bool method_4(cdc::CdcPlayer *cdcPlayer) override { return static_cast<DX3Player*>(cdcPlayer)->method_4(); }
	bool uninit_a(cdc::CdcPlayer *cdcPlayer) override { return static_cast<DX3Player*>(cdcPlayer)->uninit_a(); }
	bool uninit_b(cdc::CdcPlayer *cdcPlayer) override { return static_cast<DX3Player*>(cdcPlayer)->uninit_b(); }
};

void setupDX3PlayerDelegate() {
	static DX3PlayerDelegate delegate;
	cdc::CdcPlayer::s_delegate = &delegate;
}

// -------------------------------------------------------------------------- //

float DXPlayerAPI::getHealth() { return cdcPlayer->health.Total(); }
