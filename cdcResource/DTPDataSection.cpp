#include <cstddef>
#include <unordered_map>
#include <cstring>
#include <string>
#include <cstring> // for memcpy
#include "DTPDataSection.h"
#include "cdcFile/FileHelpers.h"
#ifdef ICARUS_NATIVE_RESOURCES
#include "cdcSound/SoundConvert.h"

static constexpr uint32_t kSoundPlex = 13; // resource type
#endif

DTPDataSection::DTPData *DTPDataSection::dtpData[0x18000];
std::unordered_map<uint32_t, std::string> dtpPaths;
bool loadedNames = false;

uint32_t DTPDataSection::StartResource(uint32_t sectionId, uint32_t sectionSubType, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) {
	static_assert(offsetof(DTPData, data) % 16 == 0 && (sizeof(void*) != 4 || offsetof(DTPData, data) == 16));
	if (sectionId >= 0x18000 || size > UINT32_MAX - sizeof(DTPData)) {
		// FatalError("Out of range DTPData ID [%d >= %d]!", sectionId, 0x18000);
		return ~0u;
	}

	DTPData *&dtp = dtpData[sectionId];

	if (dtp) {
		if (dtp->payloadSize != size || dtp->refCount == UINT16_MAX) return UINT32_MAX;
		dtp->refCount++;
		alreadyLoaded = true;
		return sectionId;

	} else {
		// dtp = (DTPData*) new (sectionAllocator, 0) char[size+16];
		dtp = reinterpret_cast<DTPData*>(new char[sizeof(DTPData) + size]);
		dtp->payloadSize = size;
		dtp->sectionWord6 = unknown6;
		dtp->refCount = 1;
		dtp->awaitingConstruction = true;
		dtp->resourceType = sectionSubType;
#ifdef ICARUS_NATIVE_RESOURCES
		dtp->sound = sectionSubType == kSoundPlex ? new cdc::NativeSoundRoot : nullptr;
#endif
		alreadyLoaded = false;
		return sectionId;
	}
}

void DTPDataSection::ReleaseResource(uint32_t id) {
	if (id >= 0x18000 || !dtpData[id]) return;
	DTPData *&dtp = dtpData[id];
	if (--dtp->refCount == 0) {
		// TODO
#ifdef ICARUS_NATIVE_RESOURCES
		delete dtp->sound;
#endif
		delete[] reinterpret_cast<char*>(dtp);
		dtp = nullptr;
	}
}

void DTPDataSection::HandleResourceData(uint32_t id, void* src, uint32_t size, uint32_t offset) {
	if (id >= 0x18000 || !dtpData[id] || !size || !src) return;
	auto* dtp = dtpData[id];
	if (offset > dtp->payloadSize || size > dtp->payloadSize - offset) return;
	memcpy(dtp->data + offset, src, size);
}

void DTPDataSection::HandleResourceEnd(uint32_t id, void *drmSectionHeader) {
	// TODO
}

void DTPDataSection::construct(uint32_t id, void *drmSectionHeader) {
	dtpData[id]->awaitingConstruction = false;
	// TODO
}

void* DTPDataSection::GetBasePointer(uint32_t id) {
#ifdef ICARUS_NATIVE_RESOURCES
	if (id < 0x18000 && dtpData[id] && dtpData[id]->sound)
		return dtpData[id]->sound->get();
#endif
	return id < 0x18000 && dtpData[id] ? dtpData[id]->data : nullptr;
}

#ifdef ICARUS_NATIVE_RESOURCES
bool DTPDataSection::constructResolved(uint32_t id, const cdc::SectionRecord& record, uint32_t section) {
	auto *dtp = dtpData[id];
	if (dtp->sound && !dtp->sound->convert(record, reinterpret_cast<uintptr_t>(dtp->data))) {
		fprintf(stderr, "DTP %u: malformed sound\n", id);
		return false;
	}
	construct(id, nullptr);
	return true;
}

void* DTPDataSection::GetResolveBasePointer(uint32_t id) {
	return id < 0x18000 && dtpData[id] ? dtpData[id]->data : nullptr;
}
#endif

uint32_t DTPDataSection::FindResource(uint32_t id) {
	if (id < 0x18000 && dtpData[id] && dtpData[id]->refCount > 0)
		return id;
	return ~0u;
}

void *DTPDataSection::getPointer(uint32_t id) {
	if (id >= 0x18000)
		return nullptr;

	DTPData *dtp = dtpData[id];
	if (!dtp || dtp->awaitingConstruction)
		return nullptr;

#ifdef ICARUS_NATIVE_RESOURCES
	if (dtp->sound)
		return dtp->sound->get();
#endif
	return (void*)dtp->data;
}

static char *copyLine(char *dst, char *src) {
	if (*src && *src != '\n') {
		while (*src && *src != '\r') {
			*dst++ = *src++;
			if (*src == '\n') {
				src++;
				break;
			}
		}
	}
	while (*src == '\n' || *src == '\r')
		src++;
	*dst = '\0';
	return src;
}

void DTPDataSection::ReadIDs() {
	if (loadedNames)
		return;
	loadedNames = true;
	
	char *filelist = cdc::FSHelper_ReadFile("pc-dev\\dtpdata.ids");
	if (!filelist)
		return;

	char buffer[512];
	int numLines; 
	auto *cursor = copyLine(buffer, filelist);
	sscanf(buffer, "%d", &numLines);

	for (int32_t i=0; i<numLines; i++) {
		cursor = copyLine(buffer, cursor);
		int number=-1, read=0;
		if (sscanf(buffer, "%d,%n", &number, &read) != EOF)
			dtpPaths[number] = std::string(buffer + read);
	}
}

const char *DTPDataSection::GetName(uint32_t id) {
	ReadIDs();
	if (auto it = dtpPaths.find(id); it != dtpPaths.end())
		return it->second.c_str();
	else
		return nullptr;
}
