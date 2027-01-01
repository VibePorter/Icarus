#pragma once
#include <memory>
#include <vector>
#include "game/DeferredRenderingObject.h"
#include "game/LensFlareAndCoronaID.h"
#include "game/dtp/objecttypes/npcintro.h"
#include "game/dtp/objecttypes/playerintro.h"
#include "game/script/game/TriggerVolumeData.h"
#include "cdc/dtp/objecttypes/deadbodyintro.h"
#include "cdc/dtp/objecttypes/uberobject.h"

namespace cdc {

struct SectionRecord;

// Extra data of an intro with native pointers. Its layout depends on the object family.
struct NativeIntroExtraData {
	static constexpr uint32_t UberObject = 2, Player = 3, Npc = 0x53, Deferred = 0x50, LensFlare = 0x5B, TriggerVolume = TriggerVolumeExtraData::family, DeadBody = dtp::IntroDataDeadBody::family;
	static bool handles(uint32_t family) {
		return family == UberObject || family == Player || family == Npc || family == Deferred || family == LensFlare || family == TriggerVolume || family == DeadBody;
	}

	uint32_t family = 0;
	DeferredRenderingExtraData deferred {};
	LensFlareAndCoronaExtraData lensFlare {};
	TriggerVolumeExtraData trigger {};
	std::vector<Billboard> billboards;
	dtp::IntroDataUberObject uber {};
	std::vector<uint32_t> startEvents, email, programs, elevatorIds;
	std::vector<dtp::UberObjectMotionChange> motions;
	std::vector<dtp::UberObjectSetting> settings; // whose values stay in the payload
	std::vector<dtp::UberObjectLink> links;
	std::vector<dtp::Loot> loot;
	std::vector<std::vector<dtp::LootItem>> items;
	std::shared_ptr<void> newspaper;
	dtp::IntroDataPlayer player {};
	dtp::IntroDataNpc npc {};
	dtp::NpcVoice voice {};
	dtp::IntroDataDeadBody deadBody {};
	std::vector<dtp::LootItem> bodyItems;
	std::vector<dtp::NpcItem> npcItems;
	dtp::NpcBehaviour behaviour {};
	dtp::NpcAtAnchor occupation {}; // the anchor is only used by behaviours at one
	std::vector<dtp::NpcOccupation> occupationEntries;
	dtp::NpcRoute route {};
	uintptr_t routeSet = 0; // in the payload, for NativeLevel
	std::vector<dtp::InitialItem> initialItems;
	std::vector<dtp::InitialAugmentation> augmentations;
	std::vector<std::vector<uint32_t>> upgrades;

	void *data() {
		if (family == UberObject) return &uber;
		if (family == Player) return &player;
		if (family == Npc) return &npc;
		if (family == LensFlare) return &lensFlare;
		if (family == TriggerVolume) return &trigger;
		if (family == DeadBody) return &deadBody;
		return &deferred;
	}
};

// Returns null if the family has no conversion, or if a block leaves its section. Materials
// and textures are runtime objects and stay as they are.
std::unique_ptr<NativeIntroExtraData> convertIntroExtraData(const SectionRecord& record, uintptr_t address, uint32_t family);

// A list of them. False if it is malformed
bool convertOccupations(const SectionRecord& record, uintptr_t address, dtp::NpcOccupations& out, std::vector<dtp::NpcOccupation>& entries);

// The light of an effect (dlfxdata), for getDtp
std::shared_ptr<void> convertDtp(const SectionRecord& record, uintptr_t address, DeferredRenderingExtraData*);

}
