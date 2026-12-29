#pragma once
#include "ResolveSection.h"

namespace cdc {

class AnimationSection : public ResolveSection {
public:
	uint32_t StartResource(uint32_t sectionId, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) override;
	void ReleaseResource(uint32_t id) override;
	void HandleResourceData(uint32_t id, void *src, uint32_t size, uint32_t offset) override;
	void HandleResourceEnd(uint32_t id, void *drmSectionHeader) override {}
#ifdef ICARUS_NATIVE_RESOURCES
	bool constructResolved(uint32_t id, const SectionRecord& record, uint32_t section) override;
#endif
	void* GetBasePointer(uint32_t) override;
	void* GetResolveBasePointer(uint32_t) override;
	uint32_t FindResource(uint32_t) override;
};

}
