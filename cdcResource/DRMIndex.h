#pragma once
#include <map>
#include <memory>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include "DRM.h"

// retain info about DRM structure for displaying in imgui

struct LoadedSection {
	std::shared_ptr<std::string> drmPath;
	uint32_t sectionIndex;
	uint32_t size; // 0xffffffff indicates wrapped resource
};

class DRMIndex {
	using Addresses = std::multimap<uintptr_t, LoadedSection>;
	std::unordered_map<std::string, std::vector<Addresses::iterator>> byOwner;
public:
	DRMIndex() = default;
	DRMIndex(const DRMIndex&) = delete;
	DRMIndex& operator=(const DRMIndex&) = delete;
	std::unordered_map<std::string, std::vector<cdc::DRMSectionHeader>> sectionHeaders;
	Addresses loadedSections;
	void track(void* address, LoadedSection section);
	void* payload(const std::string& path, uint32_t section) const;
	void retire(const char* path);
};

extern DRMIndex drmIndex;

bool locate(void *ptr, cdc::DRMSectionHeader *&header, ptrdiff_t &offset, LoadedSection **loadedSection=nullptr);
