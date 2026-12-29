#pragma once
#include <cstddef>
#include <memory>
#include "ResolveSection.h"

namespace cdc {

class ObjectSection : public ResolveSection {
	struct Payload; // owns what ObjectTracker::objBlob points to
	std::unique_ptr<Payload[]> payloads;
public:
	ObjectSection();
	~ObjectSection() override;
	using ResolveSection::StartResource;
	uint32_t StartResource(uint32_t sectionId, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) override; // 0x04
	void ReleaseResource(uint32_t id) override; // 0x14
	void HandleResourceData(uint32_t id, void* src, uint32_t size, uint32_t offset) override; // 0x18
	void HandleResourceEnd(uint32_t id, void *drmSectionHeader) override {}
	bool constructResolved(uint32_t id, const SectionRecord& record, uint32_t section) override; // replaces construct, 0x24
	void* GetBasePointer(uint32_t) override; // 0x30
	void* GetResolveBasePointer(uint32_t) override; // 0x34
	uint32_t FindResource(uint32_t) override;  // 0x44
};

}
