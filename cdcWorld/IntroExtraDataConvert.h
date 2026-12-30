#pragma once
#include <memory>
#include <vector>
#include "game/DeferredRenderingObject.h"
#include "game/LensFlareAndCoronaID.h"
#include "game/script/game/TriggerVolumeData.h"
#include "cdc/dtp/objecttypes/uberobject.h"

namespace cdc {

struct SectionRecord;

// Extra data of an intro with native pointers. Its layout depends on the object family.
struct NativeIntroExtraData {
	static constexpr uint32_t UberObject = 2, Deferred = 0x50, LensFlare = 0x5B, TriggerVolume = TriggerVolumeExtraData::family;
	static bool handles(uint32_t family) {
		return family == UberObject || family == Deferred || family == LensFlare || family == TriggerVolume;
	}

	uint32_t family = 0;
	DeferredRenderingExtraData deferred {};
	LensFlareAndCoronaExtraData lensFlare {};
	TriggerVolumeExtraData trigger {};
	std::vector<Billboard> billboards;
	dtp::IntroDataUberObject uber {};
	std::vector<uint32_t> email, programs;
	std::vector<dtp::UberObjectLink> links;
	std::vector<dtp::Loot> loot;
	std::vector<std::vector<dtp::LootItem>> items;

	void *data() {
		if (family == UberObject) return &uber;
		if (family == LensFlare) return &lensFlare;
		if (family == TriggerVolume) return &trigger;
		return &deferred;
	}
};

// Returns null if the family has no conversion, or if a block leaves its section. Materials
// and textures are runtime objects and stay as they are.
std::unique_ptr<NativeIntroExtraData> convertIntroExtraData(const SectionRecord& record, uintptr_t address, uint32_t family);

}
