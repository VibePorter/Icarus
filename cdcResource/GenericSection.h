#pragma once
#include "ResolveSection.h"
#include <memory>
#include <unordered_map>
#include <vector>

namespace cdc {

class GenericSection : public ResolveSection {
    struct Buffer {
        uint32_t section, size;
        std::unique_ptr<char[]> data;
    };
    std::unordered_map<uint32_t, Buffer> buffers;
    std::unordered_map<uint32_t, std::vector<uint32_t>> bindings;
    uint32_t next = 1;
public:
	uint32_t StartResource(uint32_t sectionId, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) override; // 0x04
	using ResolveSection::StartResource;
	void ReleaseResource(uint32_t id) override;
	void HandleResourceData(uint32_t id, void* src, uint32_t size, uint32_t offset) override; // 0x18
	void HandleResourceEnd(uint32_t id, void *drmSectionHeader) override {} // 0x1C
	// inherit construct
	void *GetBasePointer(uint32_t) override; // 0x30
	// inherit GetResolveBasePointer
	uint32_t FindResource(uint32_t) override; // 0x44
};

}
