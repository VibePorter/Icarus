#pragma once
#include <memory>
#include <vector>
#include "game/DeferredRenderingObject.h"
#include "game/LensFlareAndCoronaID.h"

namespace cdc {

struct SectionRecord;

// Extra data of an intro with native pointers. Its layout depends on the object family.
struct NativeIntroExtraData {
	static constexpr uint32_t Deferred = 0x50, LensFlare = 0x5B;
	static bool handles(uint32_t family) { return family == Deferred || family == LensFlare; }

	uint32_t family = 0;
	DeferredRenderingExtraData deferred {};
	LensFlareAndCoronaExtraData lensFlare {};
	std::vector<Billboard> billboards;

	void *data() { return family == LensFlare ? static_cast<void*>(&lensFlare) : &deferred; }
};

// Returns null if the family has no conversion, or if a block leaves its section. Materials
// and textures are runtime objects and stay as they are.
std::unique_ptr<NativeIntroExtraData> convertIntroExtraData(const SectionRecord& record, uintptr_t address, uint32_t family);

}
