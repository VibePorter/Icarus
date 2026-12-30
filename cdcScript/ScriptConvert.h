#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include "ScriptType.h"

namespace cdc {

class ResolveSection;
class NativeSounds;
struct SectionRecord;

// All scripts that one DRM loaded, converted together because they can refer to
// each other in any order. Shared by these scripts and freed with the last one.
//
// Strings and the initial values of native types stay in the script payloads.
// Initial values of unknown types keep their serialized layout and can only be
// followed using the SectionRecord. The same is true for
// what m_type refers to in struct, enum, map and compound array types.
struct NativeScripts {
	struct Entry {
		ScriptType *type;
		ScriptTypeStreamData *data;
	};
	std::vector<Entry> scripts;
	std::vector<std::unique_ptr<uint64_t[]>> blocks;
	std::unordered_map<uint64_t, void*> nodes; // by payload address and kind
#ifdef ICARUS_NATIVE_RESOURCES
	std::vector<std::shared_ptr<NativeSounds>> sounds;
#endif
};

// Converts the scripts that `record` loaded through `handler`. The payloads are not
// changed. Returns null if any script is malformed.
std::shared_ptr<NativeScripts> convertScripts(const SectionRecord& record, const ResolveSection *handler);

}
