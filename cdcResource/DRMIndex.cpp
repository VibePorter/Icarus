#include "DRMIndex.h"

DRMIndex drmIndex;

void DRMIndex::track(void* address, LoadedSection section) {
	auto& owned = byOwner[*section.drmPath];
	owned.push_back(loadedSections.emplace(uintptr_t(address), std::move(section)));
}

void* DRMIndex::payload(const std::string& path, uint32_t section) const {
	auto it = byOwner.find(path);
	if (it == byOwner.end()) return nullptr;
	for (auto address : it->second)
		if (address->second.sectionIndex == section && address->second.size != UINT32_MAX)
			return reinterpret_cast<void*>(address->first);
	return nullptr;
}

void DRMIndex::retire(const char* path) {
	auto it = byOwner.find(path);
	if (it != byOwner.end()) {
		for (auto address : it->second)
			loadedSections.erase(address);
		byOwner.erase(it);
	}
	sectionHeaders.erase(path);
}

bool locate(void *ptr, cdc::DRMSectionHeader *&header, ptrdiff_t &offset, LoadedSection **loadedSection) {
	auto addr = uintptr_t(ptr);
	auto it = drmIndex.loadedSections.upper_bound(addr);
	if (it == drmIndex.loadedSections.begin())
		return false;
	--it;

	auto begin = it->first;
	// Multiple owners may register one base. A wrapper with no known
	// extent must not hide a payload registration at that same address.
	while (it->second.size == UINT32_MAX ? addr != begin : addr - begin >= it->second.size) {
		if (it == drmIndex.loadedSections.begin() || (--it)->first != begin)
			return false;
	}
	auto &loaded = it->second;
	auto headers = drmIndex.sectionHeaders.find(*loaded.drmPath);
	if (headers == drmIndex.sectionHeaders.end() || loaded.sectionIndex >= headers->second.size())
		return false;
	header = &headers->second[loaded.sectionIndex];
	offset = (addr-begin);
	if (loadedSection)
		*loadedSection = &loaded;
	return true;
}
