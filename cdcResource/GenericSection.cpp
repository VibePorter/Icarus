#include "GenericSection.h"
#include <algorithm>
#include <cstring>

namespace cdc {

uint32_t GenericSection::StartResource(uint32_t sectionId, uint32_t, uint32_t size, bool& alreadyLoaded) {
    alreadyLoaded = false;
    // Never recycle a stale handle within this handler lifetime.
    if (next == UINT32_MAX) return UINT32_MAX;
    const auto handle = next++;
    buffers.emplace(handle, Buffer{sectionId, size, std::make_unique<char[]>(size)});
    bindings[sectionId].push_back(handle);
    return handle;
}

void GenericSection::ReleaseResource(uint32_t handle) {
    auto entry = buffers.find(handle);
    if (entry == buffers.end()) return;
    auto binding = bindings.find(entry->second.section);
    auto& ids = binding->second;
    ids.erase(std::remove(ids.begin(), ids.end(), handle), ids.end());
    if (ids.empty()) bindings.erase(binding);
    buffers.erase(entry);
}

void GenericSection::HandleResourceData(uint32_t handle, void* src, uint32_t size, uint32_t offset) {
    auto entry = buffers.find(handle);
    if (entry == buffers.end() || !src || !size) return;
    const auto& buffer = entry->second;
    if (offset > buffer.size || size > buffer.size - offset) return;
    std::memcpy(buffer.data.get() + offset, src, size);
}

void* GenericSection::GetBasePointer(uint32_t handle) {
    auto entry = buffers.find(handle);
    return entry == buffers.end() ? nullptr : entry->second.data.get();
}

uint32_t GenericSection::FindResource(uint32_t sectionId) {
    auto entry = bindings.find(sectionId);
    return entry == bindings.end() ? UINT32_MAX : entry->second.back();
}

}
