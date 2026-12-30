#pragma once
#include <cstdint>

namespace cdc {

class ResolveObject;
struct SectionRecord;

class ResolveSection {
public:
	static void Create();
	static void Destroy();

	virtual ~ResolveSection() = default;
	virtual uint32_t StartResource(uint32_t, uint32_t, uint32_t, bool&) { return UINT32_MAX; } // 0x04
	virtual uint32_t StartResource(uint32_t sectionId, uint32_t, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) {
		return StartResource(sectionId, unknown6, size, alreadyLoaded);
	} // 0x08
	virtual void ReleaseResource(uint32_t id) = 0; // 0x14
	virtual void HandleResourceData(uint32_t id, void* src, uint32_t size, uint32_t offset) = 0; // 0x18
	virtual void HandleResourceEnd(uint32_t id, void *drmSectionHeader) = 0; // 0x1C
	virtual void construct(uint32_t id, void *drmSectionHeader) {}; // 0x24 (either HandleResourceReady or HandleReceiveCompleted)
	// Custom addition: construct with access to the resolved pointer slots of the owning record.
	// Return false to reject the whole resource.
	virtual bool constructResolved(uint32_t id, const SectionRecord& record, uint32_t section) {
		construct(id, nullptr);
		return true;
	}
	virtual void trackResolved(uint32_t, const SectionRecord&, uint32_t) {}
	virtual void untrackResolved(uint32_t, const SectionRecord&) {}
	virtual void* GetBasePointer(uint32_t) = 0; // 0x30
	virtual void* GetResolveBasePointer(uint32_t id) { return GetBasePointer(id); } // 0x34
	virtual uint32_t FindResource(uint32_t) = 0; // 0x44
};

extern cdc::ResolveSection *g_resolveSections[16];

}
