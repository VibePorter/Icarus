#include <cstdio>
#include <cstring>
#include "ScriptSection.h"
#include "cdcScript/ScriptConvert.h"
#include "cdcScript/ScriptType.h"

namespace cdc {

ScriptType *ScriptSection::FindScript(uint32_t domainId) { // 253
	auto it = s_scripts.find(domainId);
	if (it == s_scripts.end())
		return nullptr;
	return it->second.Get(); // this might run RemReference on the HandleData pointer
}

uint32_t ScriptSection::StartResource(uint32_t sectionId, uint32_t unknown6, uint32_t size, bool& alreadyLoaded) {
#ifdef ICARUS_NATIVE_RESOURCES
	rejected = nullptr;
#endif
	if (ScriptType *ty = FindScript(sectionId)) {
 		alreadyLoaded = true;
		ty->AddReference();
#ifdef ICARUS_NATIVE_RESOURCES
		ty->loads++;
#endif
		return sectionId;
	}

	ScriptType *ty = new ScriptType(size);

	ty->sectionId = sectionId; // HACK, for naming in the decompiler

	// call Handle::Handle
	Handle<ScriptType> newHandle(ty);

	// call operator[] which may call Handle::Handle
	// then Handle::operator= which may call RemReference (not in practice though, sectionId is not in s_script on this path)
	s_scripts[sectionId] = newHandle;
#ifdef ICARUS_NATIVE_RESOURCES
	ty->AddReference();
	ty->loads++;
#endif

	// call Handle::~Handle for newHandle which will call RemReference
	return sectionId;
}

void ScriptSection::ReleaseResource(uint32_t id) {
#ifdef ICARUS_NATIVE_RESOURCES
	ScriptType *ty = FindScript(id);
	if (!ty)
		return;
	// Script objects can keep the type a little longer, but nobody finds it anymore.
	if (--ty->loads == 0)
		s_scripts.erase(id);
	ty->RemReference();
#else
	// TODO
	// s_loader.RemoveLink(ty);
#endif
}

void ScriptSection::HandleResourceData(uint32_t domainId, void* src, uint32_t size, uint32_t offset) {
	ScriptType *ty = FindScript(domainId);
	if (!ty || offset > ty->size || size > ty->size - offset) {
		fprintf(stderr, "Script %x: ignoring data for an unknown script or outside its size\n", domainId);
		return;
	}
	memcpy((char*)GetResolveBasePointer(domainId) + offset, src, size);
	// return size;
}

#ifdef ICARUS_NATIVE_RESOURCES
void ScriptSection::HandleResourceEnd(uint32_t domainId, void *drmSectionHeader) {}

// The first script of a DRM converts and links all of them.
bool ScriptSection::constructResolved(uint32_t domainId, const SectionRecord& record, uint32_t section) {
	if (rejected == &record)
		return false;
	if (FindScript(domainId)->blob)
		return true;
	auto converted = convertScripts(record, this);
	if (!converted) {
		fprintf(stderr, "Script %x or another script of the same DRM: malformed\n", domainId);
		rejected = &record;
		return false;
	}
	for (auto& script : converted->scripts) {
		script.type->blob = script.data;
		script.type->native = converted;
		s_loader.LoadScriptType(script.type);
	}
	s_loader.Link();
	return true;
}
#else
void ScriptSection::HandleResourceEnd(uint32_t domainId, void *drmSectionHeader) {
	ScriptType *ty = FindScript(domainId);
	s_loader.LoadScriptType(ty);
}

void ScriptSection::construct(uint32_t domainId, void *) {
	s_loader.Link();
}
#endif

void *ScriptSection::GetBasePointer(uint32_t domainId) {
	return FindScript(domainId);
}

void *ScriptSection::GetResolveBasePointer(uint32_t domainId) {
	if (ScriptType *ty = FindScript(domainId))
#ifdef ICARUS_NATIVE_RESOURCES
		return ty->payload;
#else
		return ty->blob;
#endif
	return nullptr;
}

uint32_t ScriptSection::FindResource(uint32_t sectionId) {
	if (FindScript(sectionId))
		return sectionId;
	return ~0u;
}

}
