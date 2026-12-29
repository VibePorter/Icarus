#include <cstdio>
#include <cstring> // for memcpy
#include "MaterialSection.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/IMaterial.h"
#include "cdcRender/MaterialConvert.h"

namespace cdc {

uint32_t MaterialSection::StartResource(uint32_t sectionId, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) {
	auto &entry = materials[sectionId];

	if (entry.refCount != 0) {
		entry.refCount++;
		alreadyLoaded = true;
		return sectionId;

	} else {
		entry.material = g_renderDevice->createMaterial();
		entry.blob = new char[size]; // TODO
		entry.refCount = 1;
		entry.size = size;
		entry.unknown6 = unknown6;
		alreadyLoaded = false;
		return sectionId;
	}
}

void MaterialSection::ReleaseResource(uint32_t id) {
	auto it = materials.find(id);
	if (it == materials.end())
		return;
	if (--it->second.refCount == 0) {
		delete[] it->second.blob;
		it->second.material->Release();
		materials.erase(it);
	}
}

void MaterialSection::HandleResourceData(uint32_t sectionId, void* src, uint32_t size, uint32_t offset) {
	auto it = materials.find(sectionId);
	if (it == materials.end() || !it->second.blob || offset > it->second.size || size > it->second.size - offset) {
		fprintf(stderr, "Material %x: ignoring data for an unknown or loaded material or outside its size\n", sectionId);
		return;
	}
	memcpy(it->second.blob + offset, src, size);
}

bool MaterialSection::constructResolved(uint32_t sectionId, const SectionRecord& record, uint32_t section) {
	auto &entry = materials[sectionId];
#ifdef ICARUS_NATIVE_RESOURCES
	auto converted = std::make_unique<NativeMaterial>();
	if (!convertMaterial(record, section, *converted)) {
		fprintf(stderr, "Material %x: malformed\n", sectionId);
		return false;
	}
	entry.material->load(std::move(converted));
	delete[] entry.blob;
#else
	entry.material->load((MaterialBlob*)entry.blob); // takes ownership
#endif
	entry.blob = nullptr;
	return true;
}

void* MaterialSection::GetBasePointer(uint32_t sectionId) {
	auto it = materials.find(sectionId);
	return it != materials.end() ? it->second.material : nullptr;
}

void* MaterialSection::GetResolveBasePointer(uint32_t sectionId) {
	auto it = materials.find(sectionId);
	return it != materials.end() ? it->second.blob : nullptr;
}

uint32_t MaterialSection::FindResource(uint32_t sectionId) {
	if (auto it = materials.find(sectionId); it != materials.end())
		return sectionId;
	else
		return ~0u;
}

}
