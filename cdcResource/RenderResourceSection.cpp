#include <cstdio>
#include "RenderResourceSection.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/RenderResource.h"

namespace cdc {

uint32_t RenderResourceSection::StartResource(uint32_t sectionId, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) {
	return ~0;
}

uint32_t RenderResourceSection::StartResource(uint32_t sectionId, uint32_t sectionSubType, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) {
	auto &entry = resources[sectionId];

	if (entry.refCount != 0) {
		// Still share it. If skipped, FindResource would hand out a pointer that the caller doesn't own.
		if (entry.size != size)
			fprintf(stderr, "Render resource %x: cached with size %u, requested with %u\n", sectionId, entry.size, size);
		entry.refCount++;
		alreadyLoaded = true;
		return sectionId;

	} else {
		entry.resource = CommonRenderDevice::createResource(sectionSubType, size);
		entry.size = size;
		entry.refCount = 1;
		entry.todoLoading = true;
		alreadyLoaded = false;
		return sectionId;
	}
}

void RenderResourceSection::ReleaseResource(uint32_t id) {
	auto it = resources.find(id);
	if (it == resources.end())
		return;
	if (--it->second.refCount == 0) {
		if (it->second.resource)
			it->second.resource->resFree();
		resources.erase(it);
	}
}

void RenderResourceSection::HandleResourceData(uint32_t sectionId, void* src, uint32_t size, uint32_t offset) {
	if (sectionId == 0x1F6E)
		return; // huh, interesting

	auto it = resources.find(sectionId);
	if (it == resources.end() || offset > it->second.size || size > it->second.size - offset) {
		fprintf(stderr, "Render resource %x: ignoring data for an unknown resource or outside its size\n", sectionId);
		return;
	}
	RenderResource *res = it->second.resource;

	if (res == nullptr) // HACK
		printf("TODO: res is nullptr in RenderResourceSection::HandleResourceData for sectionId %x\n", sectionId);
	else
		res->resFill(src, size, offset);
}

bool RenderResourceSection::constructResolved(uint32_t id, const SectionRecord& record, uint32_t section) {
	if (id == 0x1F6E)
		// TODO
		return true;

	MapEntry& entry = resources[id];

	// printf("  resConstruct %p\n", entry.resource);

	if (entry.resource && !entry.resource->resConstructResolved(record, section)) { // HACK
		fprintf(stderr, "Render resource %x: malformed\n", id);
		return false;
	}
	entry.todoLoading = false;
	return true;
}


void* RenderResourceSection::GetBasePointer(uint32_t sectionId) {
	if (auto it = resources.find(sectionId); it != resources.end())
		return (void*)it->second.resource;
	return nullptr;
}

void* RenderResourceSection::GetResolveBasePointer(uint32_t sectionId) {
	auto it = resources.find(sectionId);
	RenderResource *res = it != resources.end() ? it->second.resource : nullptr;

	if (!res) // HACK
		return nullptr;

	return (void*)res->resGetBuffer();
}

uint32_t RenderResourceSection::GetSize(uint32_t sectionId) const {
	auto it = resources.find(sectionId);
	return it != resources.end() ? it->second.size : 0;
}

uint32_t RenderResourceSection::FindResource(uint32_t sectionId) {
	if (auto it = resources.find(sectionId); it != resources.end())
		return sectionId;
	else
		return ~0u;
}

}
